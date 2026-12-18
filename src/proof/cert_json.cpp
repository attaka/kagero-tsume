#include "json_value.hpp"
#include "verifier.hpp"

#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace kagero::proof {
using namespace json_detail;

VerificationResult parse_certificate_json(
    const std::string& json_text,
    ProofCertificate& out_cert,
    ProfileScope scope,
    const VerifyBudget& budget) {
    auto malformed = [](const std::string& msg) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, msg);
    };

    if (budget.external_stop && budget.external_stop->load(std::memory_order_relaxed)) {
        return VerificationResult::make_failure(
            VerificationFailureKind::VERIFY_EXTERNAL_STOP, "external_stop triggered at JSON entry");
    }
    if (budget.force_deadline_expired) {
        return VerificationResult::make_failure(
            VerificationFailureKind::VERIFY_TIME_LIMIT, "verification deadline expired at JSON entry");
    }
    if (json_text.size() > budget.max_verify_bytes) {
        return VerificationResult::make_failure(
            VerificationFailureKind::VERIFY_MEMORY_LIMIT, "raw JSON exceeds max_verify_bytes");
    }

    JsonValue root_val;
    std::string parse_err;
    JsonParser parser(json_text, budget);
    if (!parser.parse(root_val, parse_err)) {
        if (parser.failure_kind() != VerificationFailureKind::MALFORMED_HEADER_OR_SFEN) {
            return VerificationResult::make_failure(parser.failure_kind(), parse_err);
        }
        return malformed("JSON syntax error: " + parse_err);
    }
    if (!root_val.is_obj()) {
        return malformed("JSON root must be an object");
    }
    const auto& root = std::get<JsonObject>(root_val.data);

    // Step 1: format_version MUST be checked first -> UNKNOWN(UNSUPPORTED_FORMAT_VERSION)
    const JsonValue* fv = find_field(root, "format_version");
    if (!fv || !fv->is_str()) {
        return malformed("missing or non-string format_version");
    }
    out_cert.header.format_version = std::get<std::string>(fv->data);
    const bool is_v2 = (out_cert.header.format_version == CERT_FORMAT_V2);
    if (out_cert.header.format_version != CERT_FORMAT_V1 && !is_v2) {
        return VerificationResult::make_failure(
            VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION,
            "unsupported format_version: " + out_cert.header.format_version);
    }

    // Step 2a: Unknown root fields forbidden (additionalProperties: false)
    for (const auto& kv : root) {
        const std::string& k = kv.first;
        if (k != "format_version" && k != "certificate_kind" && k != "ruleset" &&
            k != "initial_sfen" && k != "initial_history_moves" && k != "attacker" &&
            k != "bound_plies" && k != "claim" && k != "claim_scope" && k != "dag" &&
            !(is_v2 && (k == "price" || k == "root_move"))) {
            return malformed("unknown root JSON field: " + k);
        }
    }

    // Step 2b: ruleset / profile -> UNKNOWN(UNSUPPORTED_PROFILE)
    const JsonValue* rs_val = find_field(root, "ruleset");
    if (!rs_val || !rs_val->is_obj()) {
        return malformed("missing or non-object ruleset");
    }
    const auto& rs_obj = std::get<JsonObject>(rs_val->data);
    for (const auto& kv : rs_obj) {
        const std::string& k = kv.first;
        if (k != "king_mode" && k != "defender_hand_mode" && k != "history_contract" &&
            k != "mudaai_mode" && k != "uchifuzume") {
            return malformed("unknown ruleset JSON field: " + k);
        }
    }

    auto get_req_str = [&](const JsonObject& o, const char* k, std::string& dst) -> bool {
        const JsonValue* v = find_field(o, k);
        if (!v || !v->is_str()) return false;
        dst = std::get<std::string>(v->data);
        return true;
    };

    std::string km_str, dhm_str, hc_str, mm_str, uf_str;
    if (!get_req_str(rs_obj, "king_mode", km_str) ||
        !get_req_str(rs_obj, "defender_hand_mode", dhm_str) ||
        !get_req_str(rs_obj, "history_contract", hc_str) ||
        !get_req_str(rs_obj, "mudaai_mode", mm_str) ||
        !get_req_str(rs_obj, "uchifuzume", uf_str)) {
        return malformed("missing required ruleset field");
    }

    Ruleset rs;
    if (km_str == "single_king") rs.king_mode = KingMode::SINGLE_KING;
    else if (km_str == "dual_king") rs.king_mode = KingMode::DUAL_KING;
    else rs.king_mode = KingMode::UNKNOWN;

    if (dhm_str == "remaining") rs.defender_hand_mode = DefenderHandMode::REMAINING;
    else if (dhm_str == "explicit") rs.defender_hand_mode = DefenderHandMode::EXPLICIT;
    else rs.defender_hand_mode = DefenderHandMode::UNKNOWN;

    if (hc_str == "contract_b") rs.history_contract = HistoryContract::CONTRACT_B;
    else if (hc_str == "contract_a") rs.history_contract = HistoryContract::CONTRACT_A;
    else rs.history_contract = HistoryContract::UNKNOWN;

    if (mm_str == "none_base_model") rs.mudaai_mode = MudaaiMode::NONE_BASE_MODEL;
    else rs.mudaai_mode = MudaaiMode::UNKNOWN;

    if (uf_str == "forbidden") rs.uchifuzume = UchifuzumeMode::FORBIDDEN;
    else rs.uchifuzume = UchifuzumeMode::UNKNOWN;

    out_cert.header.ruleset = rs;
    if (auto prof_err = check_ruleset_support(rs, scope);
        prof_err != VerificationFailureKind::NONE) {
        return VerificationResult::make_failure(prof_err, "unsupported ruleset/profile");
    }

    // Step 3: Header fields & consistency
    std::string ck_str, atk_str, cl_str, cs_str;
    if (!get_req_str(root, "certificate_kind", ck_str) ||
        !get_req_str(root, "initial_sfen", out_cert.header.initial_sfen) ||
        !get_req_str(root, "attacker", atk_str) ||
        !get_req_str(root, "claim", cl_str) ||
        !get_req_str(root, "claim_scope", cs_str)) {
        return malformed("missing required header field");
    }

    if (ck_str == "mate") out_cert.header.certificate_kind = CertificateKind::MATE;
    else if (ck_str == "no_mate") out_cert.header.certificate_kind = CertificateKind::NO_MATE;
    else if (ck_str == "value_upper_bound") out_cert.header.certificate_kind = CertificateKind::VALUE_UPPER_BOUND;
    else if (ck_str == "value_lower_bound") out_cert.header.certificate_kind = CertificateKind::VALUE_LOWER_BOUND;
    else return malformed("invalid certificate_kind: " + ck_str);

    if (atk_str == "black") out_cert.header.attacker = Color::BLACK;
    else if (atk_str == "white") out_cert.header.attacker = Color::WHITE;
    else return malformed("invalid attacker: " + atk_str);

    if (cl_str == "forced_mate") out_cert.header.claim = ClaimKind::FORCED_MATE;
    else if (cl_str == "unbounded_no_mate") out_cert.header.claim = ClaimKind::UNBOUNDED_NO_MATE;
    else if (cl_str == "mate_upper_bound") out_cert.header.claim = ClaimKind::MATE_UPPER_BOUND;
    else if (cl_str == "mate_lower_bound") out_cert.header.claim = ClaimKind::MATE_LOWER_BOUND;
    else return malformed("invalid claim: " + cl_str);

    if (cs_str == "positional_and_history") out_cert.header.claim_scope = ClaimScope::POSITIONAL_AND_HISTORY;
    else if (cs_str == "conditional_on_initial_history") out_cert.header.claim_scope = ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY;
    else return malformed("invalid claim_scope: " + cs_str);

    const JsonValue* ihm_val = find_field(root, "initial_history_moves");
    if (!ihm_val || !ihm_val->is_arr()) {
        return malformed("missing or non-array initial_history_moves");
    }
    out_cert.header.initial_history_moves.clear();
    for (const auto& elem : std::get<JsonArray>(ihm_val->data)) {
        if (!elem.is_str()) return malformed("initial_history_moves element must be string");
        out_cert.header.initial_history_moves.push_back(std::get<std::string>(elem.data));
    }

    const JsonValue* bp_val = find_field(root, "bound_plies");
    if (!bp_val) {
        return malformed("missing bound_plies field");
    }
    if (bp_val->is_null()) {
        out_cert.header.bound_plies = std::nullopt;
    } else {
        auto u = bp_val->as_u32();
        if (!u.has_value()) return malformed("bound_plies must be null or uint32");
        out_cert.header.bound_plies = *u;
    }

    // Step 3a (v2): optional root_move restriction
    out_cert.header.root_move.reset();
    if (is_v2) {
        if (const JsonValue* rm = find_field(root, "root_move")) {
            if (rm->is_str() && rules::parse_usi_move(std::get<std::string>(rm->data)).has_value()) {
                out_cert.header.root_move = std::get<std::string>(rm->data);
            } else {
                return malformed("root_move must be a USI move string");
            }
        }
    }

    // Step 3b (v2): price spec
    out_cert.header.price = PriceSpec{};
    if (is_v2) {
        const JsonValue* pr_val = find_field(root, "price");
        if (!pr_val || !pr_val->is_obj()) return malformed("kagero.cert.v2 requires object price");
        const auto& pr_obj = std::get<JsonObject>(pr_val->data);
        for (const auto& kv : pr_obj) {
            if (kv.first != "mode" && kv.first != "pairs") return malformed("unknown price JSON field: " + kv.first);
        }
        std::string mode_str;
        if (!get_req_str(pr_obj, "mode", mode_str)) return malformed("missing price.mode");
        if (mode_str == "zero_set") out_cert.header.price.mode = PriceMode::ZERO_SET;
        else if (mode_str == "one_set") out_cert.header.price.mode = PriceMode::ONE_SET;
        else return malformed("invalid price.mode: " + mode_str);
        const JsonValue* pairs_val = find_field(pr_obj, "pairs");
        if (!pairs_val || !pairs_val->is_arr()) return malformed("missing or non-array price.pairs");
        for (const auto& pv : std::get<JsonArray>(pairs_val->data)) {
            if (!pv.is_obj()) return malformed("price.pairs element must be object");
            const auto& p_obj = std::get<JsonObject>(pv.data);
            for (const auto& kv : p_obj) {
                if (kv.first != "parent_sfen" && kv.first != "interposition" && kv.first != "capture") {
                    return malformed("unknown price pair JSON field: " + kv.first);
                }
            }
            PricePair pp;
            if (!get_req_str(p_obj, "parent_sfen", pp.parent_sfen) ||
                !get_req_str(p_obj, "interposition", pp.interposition) ||
                !get_req_str(p_obj, "capture", pp.capture)) {
                return malformed("missing price pair field");
            }
            out_cert.header.price.pairs.push_back(std::move(pp));
        }
    }

    if (auto hdr_res = validate_header_metadata(out_cert.header, scope);
        hdr_res.status != VerificationStatus::VALID) {
        return hdr_res;
    }

    // Step 4: DAG object
    const JsonValue* dag_val = find_field(root, "dag");
    if (!dag_val || !dag_val->is_obj()) {
        return malformed("missing or non-object dag");
    }
    const auto& dag_obj = std::get<JsonObject>(dag_val->data);
    for (const auto& kv : dag_obj) {
        if (kv.first != "root" && kv.first != "nodes") {
            return malformed("unknown dag JSON field: " + kv.first);
        }
    }
    const JsonValue* root_id_val = find_field(dag_obj, "root");
    if (!root_id_val) return malformed("missing dag.root");
    auto root_u32 = root_id_val->as_u32();
    if (!root_u32.has_value()) return malformed("dag.root must be uint32");
    out_cert.dag.root = *root_u32;

    const JsonValue* nodes_val = find_field(dag_obj, "nodes");
    if (!nodes_val || !nodes_val->is_arr()) {
        return malformed("missing or non-array dag.nodes");
    }
    const auto& nodes_arr = std::get<JsonArray>(nodes_val->data);
    out_cert.dag.nodes.clear();
    out_cert.dag.nodes.reserve(nodes_arr.size());

    for (const auto& nv : nodes_arr) {
        if (!nv.is_obj()) return malformed("dag.nodes element must be object");
        const auto& n_obj = std::get<JsonObject>(nv.data);
        for (const auto& kv : n_obj) {
            if (kv.first != "id" && kv.first != "kind" &&
                kv.first != "path_dependent" && kv.first != "edges") {
                return malformed("unknown node JSON field: " + kv.first);
            }
        }
        const JsonValue* id_v = find_field(n_obj, "id");
        const JsonValue* kind_v = find_field(n_obj, "kind");
        const JsonValue* pd_v = find_field(n_obj, "path_dependent");
        const JsonValue* edges_v = find_field(n_obj, "edges");
        if (!id_v || !kind_v || !kind_v->is_str() || !edges_v || !edges_v->is_arr()) {
            return malformed("missing or invalid node field");
        }
        bool path_dep = false;
        if (out_cert.header.certificate_kind == CertificateKind::VALUE_LOWER_BOUND) {
            if (!pd_v || !pd_v->is_bool()) {
                return malformed("value_lower_bound node requires boolean path_dependent");
            }
            path_dep = std::get<bool>(pd_v->data);
        } else if (pd_v != nullptr) {
            if (!pd_v->is_bool()) {
                return malformed("node.path_dependent must be boolean");
            }
            path_dep = std::get<bool>(pd_v->data);
        }
        auto id_u32 = id_v->as_u32();
        if (!id_u32.has_value()) return malformed("node.id must be uint32");

        DagNode node;
        node.id = *id_u32;
        node.path_dependent = path_dep;
        const std::string& ks = std::get<std::string>(kind_v->data);
        if (ks == "mated") node.kind = DagNodeKind::MATED;
        else if (ks == "attack_or") node.kind = DagNodeKind::ATTACK_OR;
        else if (ks == "defend_and") node.kind = DagNodeKind::DEFEND_AND;
        else if (ks == "no_checks") node.kind = DagNodeKind::NO_CHECKS;
        else if (ks == "repetition") node.kind = DagNodeKind::REPETITION;
        else if (ks == "bound_exhausted") node.kind = DagNodeKind::BOUND_EXHAUSTED;
        else if (ks == "attack_all") node.kind = DagNodeKind::ATTACK_ALL;
        else if (ks == "defend_choice") node.kind = DagNodeKind::DEFEND_CHOICE;
        else node.is_known_kind = false;

        const auto& e_arr = std::get<JsonArray>(edges_v->data);
        node.edges.reserve(e_arr.size());
        for (const auto& ev : e_arr) {
            if (!ev.is_obj()) return malformed("edge element must be object");
            const auto& e_obj = std::get<JsonObject>(ev.data);
            for (const auto& kv : e_obj) {
                if (kv.first != "move" && kv.first != "child" && !(is_v2 && kv.first == "cost")) {
                    return malformed("unknown edge JSON field: " + kv.first);
                }
            }
            const JsonValue* mv_v = find_field(e_obj, "move");
            const JsonValue* ch_v = find_field(e_obj, "child");
            if (!mv_v || !mv_v->is_str() || !ch_v) {
                return malformed("missing or invalid edge field");
            }
            auto ch_u32 = ch_v->as_u32();
            if (!ch_u32.has_value()) return malformed("edge.child must be uint32");
            uint8_t cost = 1;
            if (is_v2) {
                const JsonValue* c_v = find_field(e_obj, "cost");
                auto c_u32 = c_v ? c_v->as_u32() : std::nullopt;
                if (!c_u32.has_value() || *c_u32 > 1u) return malformed("kagero.cert.v2 edge requires cost 0 or 1");
                cost = static_cast<uint8_t>(*c_u32);
            }
            node.edges.push_back(DagEdge{std::get<std::string>(mv_v->data), *ch_u32, cost});
        }
        out_cert.dag.nodes.push_back(std::move(node));
    }

    return VerificationResult::make_valid();
}

} // namespace kagero::proof
