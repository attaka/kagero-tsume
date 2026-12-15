#include "cert_json.hpp"

#include "json.hpp"
#include "shogi_position.hpp"

#include <initializer_list>
#include <string>
#include <vector>

namespace kagero::proof {

namespace {

using json::Value;

CertificateParseResult fail(VerificationStatus status, VerificationFailureKind kind,
                            const std::string& detail) {
    CertificateParseResult r;
    r.error.status = status;
    r.error.failure_kind = kind;
    r.error.detail = detail;
    return r;
}

CertificateParseResult fail_invalid(VerificationFailureKind kind, const std::string& detail) {
    return fail(VerificationStatus::INVALID, kind, detail);
}

CertificateParseResult fail_unknown(VerificationFailureKind kind, const std::string& detail) {
    return fail(VerificationStatus::UNKNOWN, kind, detail);
}

bool only_keys(const Value& obj, std::initializer_list<const char*> allowed,
               std::string& bad_key) {
    for (const auto& kv : obj.object) {
        bool ok = false;
        for (const char* a : allowed) {
            if (kv.first == a) {
                ok = true;
                break;
            }
        }
        if (!ok) {
            bad_key = kv.first;
            return false;
        }
    }
    return true;
}

bool cert_kind_from(const std::string& s, CertificateKind& out) {
    if (s == "mate") { out = CertificateKind::MATE; return true; }
    if (s == "no_mate") { out = CertificateKind::NO_MATE; return true; }
    if (s == "value_upper_bound") { out = CertificateKind::VALUE_UPPER_BOUND; return true; }
    if (s == "value_lower_bound") { out = CertificateKind::VALUE_LOWER_BOUND; return true; }
    return false;
}

const char* cert_kind_str(CertificateKind k) {
    switch (k) {
        case CertificateKind::MATE: return "mate";
        case CertificateKind::NO_MATE: return "no_mate";
        case CertificateKind::VALUE_UPPER_BOUND: return "value_upper_bound";
        case CertificateKind::VALUE_LOWER_BOUND: return "value_lower_bound";
    }
    return "mate";
}

const char* claim_str(CertificateKind k) {
    switch (k) {
        case CertificateKind::MATE: return "forced_mate";
        case CertificateKind::NO_MATE: return "unbounded_no_mate";
        case CertificateKind::VALUE_UPPER_BOUND: return "mate_upper_bound";
        case CertificateKind::VALUE_LOWER_BOUND: return "mate_lower_bound";
    }
    return "forced_mate";
}

const char* kind_str(DagNodeKind k) {
    switch (k) {
        case DagNodeKind::MATED: return "mated";
        case DagNodeKind::ATTACK_OR: return "attack_or";
        case DagNodeKind::DEFEND_AND: return "defend_and";
        case DagNodeKind::NO_CHECKS: return "no_checks";
        case DagNodeKind::REPETITION: return "repetition";
        case DagNodeKind::BOUND_EXHAUSTED: return "bound_exhausted";
        case DagNodeKind::ATTACK_ALL: return "attack_all";
        case DagNodeKind::DEFEND_CHOICE: return "defend_choice";
        case DagNodeKind::UNKNOWN: return "unknown";
    }
    return "unknown";
}

bool dag_kind_from(const std::string& s, DagNodeKind& out) {
    if (s == "mated") { out = DagNodeKind::MATED; return true; }
    if (s == "attack_or") { out = DagNodeKind::ATTACK_OR; return true; }
    if (s == "defend_and") { out = DagNodeKind::DEFEND_AND; return true; }
    if (s == "no_checks") { out = DagNodeKind::NO_CHECKS; return true; }
    if (s == "repetition") { out = DagNodeKind::REPETITION; return true; }
    if (s == "bound_exhausted") { out = DagNodeKind::BOUND_EXHAUSTED; return true; }
    if (s == "attack_all") { out = DagNodeKind::ATTACK_ALL; return true; }
    if (s == "defend_choice") { out = DagNodeKind::DEFEND_CHOICE; return true; }
    return false;
}

bool u32_field(const Value& obj, const char* key, uint32_t& out) {
    const Value* v = obj.find(key);
    if (v == nullptr || !v->is(Value::Type::Number)) return false;
    uint64_t n = 0;
    if (!v->as_u64(n) || n > 0xFFFFFFFFull) return false;
    out = static_cast<uint32_t>(n);
    return true;
}

bool string_field(const Value& obj, const char* key, std::string& out) {
    const Value* v = obj.find(key);
    if (v == nullptr || !v->is(Value::Type::String)) return false;
    out = v->text;
    return true;
}

struct HistoryReplay {
    std::vector<Position> positions; // Q0 .. Qr
    std::vector<ExactBoardKey> keys;
    bool root_repeats_prefix = false;
};

// ContractA excludes index 0 from the repetition record; ContractB includes it.
bool prefix_has_repetition(const std::vector<ExactBoardKey>& keys, std::size_t r,
                           HistoryContract contract) {
    const std::size_t start = contract == HistoryContract::CONTRACT_B ? 0u : 1u;
    for (std::size_t j = 1; j < r; ++j) {
        for (std::size_t i = start; i < j; ++i) {
            if (keys[i] == keys[j]) return true;
        }
    }
    // Real-shogi fourfold repetition anywhere inside the prefix.
    for (std::size_t i = 0; i < r; ++i) {
        int count = 0;
        for (std::size_t j = 0; j < r; ++j) {
            if (keys[i] == keys[j]) ++count;
        }
        if (count >= 4) return true;
    }
    return false;
}

bool root_repeats_prefix(const std::vector<ExactBoardKey>& keys, std::size_t r,
                         HistoryContract contract) {
    const std::size_t start = contract == HistoryContract::CONTRACT_B ? 0u : 1u;
    for (std::size_t i = start; i < r; ++i) {
        if (keys[i] == keys[r]) return true;
    }
    return false;
}

} // namespace

CertificateParseResult parse_certificate_json(const std::string& text) {
    Value root;
    json::ParseError perr;
    if (!json::parse(text, root, perr)) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "json syntax error at offset " + std::to_string(perr.offset) +
                                ": " + perr.message);
    }
    if (!root.is(Value::Type::Object)) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "document root must be an object");
    }

    // (1) format_version
    {
        const Value* v = root.find("format_version");
        if (v == nullptr || !v->is(Value::Type::String)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing or non-string format_version");
        }
        if (v->text != "kagero.cert.v1") {
            return fail_unknown(VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION,
                                "unsupported format_version: " + v->text);
        }
    }

    // (2) unknown fields / profile / ruleset
    {
        std::string bad;
        if (!only_keys(root,
                       {"format_version", "certificate_kind", "ruleset", "initial_sfen",
                        "initial_history_moves", "attacker", "bound_plies", "claim", "dag",
                        "claim_scope"},
                       bad)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "unknown top-level field: " + bad);
        }
    }

    Certificate cert;
    CertificateHeader& h = cert.header;
    h.format_version = "kagero.cert.v1";

    const Value* ruleset = root.find("ruleset");
    if (ruleset == nullptr || !ruleset->is(Value::Type::Object)) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "missing ruleset object");
    }
    {
        std::string bad;
        if (!only_keys(*ruleset,
                       {"king_mode", "defender_hand_mode", "history_contract", "mudaai_mode",
                        "uchifuzume"},
                       bad)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "unknown ruleset field: " + bad);
        }
    }
    {
        std::string s;
        if (!string_field(*ruleset, "king_mode", s)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing king_mode");
        }
        if (s == "single_king") {
            h.ruleset.king_mode = KingMode::SINGLE_KING;
        } else if (s == "dual_king") {
            h.ruleset.king_mode = KingMode::DUAL_KING;
        } else {
            return fail_unknown(VerificationFailureKind::UNSUPPORTED_PROFILE,
                                "unsupported king_mode: " + s);
        }

        const Value* dhm = ruleset->find("defender_hand_mode");
        if (dhm == nullptr) {
            h.ruleset.defender_hand_mode = DefenderHandMode::REMAINING;
        } else if (!dhm->is(Value::Type::String)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "defender_hand_mode must be a string");
        } else if (dhm->text == "remaining") {
            h.ruleset.defender_hand_mode = DefenderHandMode::REMAINING;
        } else if (dhm->text == "explicit") {
            return fail_unknown(VerificationFailureKind::UNSUPPORTED_PROFILE,
                                "defender_hand_mode explicit is unsupported");
        } else {
            return fail_unknown(VerificationFailureKind::UNSUPPORTED_PROFILE,
                                "unknown defender_hand_mode: " + dhm->text);
        }

        if (!string_field(*ruleset, "history_contract", s)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing history_contract");
        }
        if (s == "contract_b") {
            h.ruleset.history_contract = HistoryContract::CONTRACT_B;
        } else if (s == "contract_a") {
            h.ruleset.history_contract = HistoryContract::CONTRACT_A;
        } else {
            return fail_unknown(VerificationFailureKind::UNSUPPORTED_PROFILE,
                                "unknown history_contract: " + s);
        }

        if (!string_field(*ruleset, "mudaai_mode", s) || s != "none_base_model") {
            return fail_unknown(VerificationFailureKind::UNSUPPORTED_PROFILE,
                                "unsupported mudaai_mode");
        }
        if (!string_field(*ruleset, "uchifuzume", s) || s != "forbidden") {
            return fail_unknown(VerificationFailureKind::UNSUPPORTED_PROFILE,
                                "unsupported uchifuzume");
        }
    }

    // certificate_kind / claim
    {
        std::string kind_s;
        if (!string_field(root, "certificate_kind", kind_s)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing certificate_kind");
        }
        if (!cert_kind_from(kind_s, h.certificate_kind)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "unknown certificate_kind: " + kind_s);
        }
        std::string claim;
        if (!string_field(root, "claim", claim)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing claim");
        }
        if (claim != claim_str(h.certificate_kind)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "claim does not match certificate_kind");
        }
        h.claim = claim;
    }

    // (3) header syntax
    if (!string_field(root, "initial_sfen", h.initial_sfen)) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "missing initial_sfen");
    }
    {
        const Value* hist = root.find("initial_history_moves");
        if (hist == nullptr || !hist->is(Value::Type::Array)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing initial_history_moves array");
        }
        for (const Value& m : hist->array) {
            if (!m.is(Value::Type::String)) {
                return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                    "initial_history_moves entries must be strings");
            }
            h.initial_history_moves.push_back(m.text);
        }
    }

    std::string attacker_s;
    if (!string_field(root, "attacker", attacker_s)) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "missing attacker");
    }
    Color attacker;
    if (attacker_s == "black") {
        attacker = BLACK;
    } else if (attacker_s == "white") {
        attacker = WHITE;
    } else {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "attacker must be black or white");
    }
    h.attacker = attacker_s;
    const Color defender = opposite(attacker);

    // bound_plies
    {
        const Value* v = root.find("bound_plies");
        if (v == nullptr) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing bound_plies");
        }
        if (v->is(Value::Type::Null)) {
            h.bound_plies = std::nullopt;
        } else if (v->is(Value::Type::Number)) {
            uint64_t n = 0;
            if (!v->as_u64(n) || n > 0xFFFFFFFFull) {
                return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                    "bound_plies is not a uint32");
            }
            h.bound_plies = static_cast<uint32_t>(n);
        } else {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "bound_plies must be an integer or null");
        }

        switch (h.certificate_kind) {
            case CertificateKind::MATE:
            case CertificateKind::NO_MATE:
                if (h.bound_plies.has_value()) {
                    return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                        "bound_plies must be null for mate/no_mate");
                }
                break;
            case CertificateKind::VALUE_UPPER_BOUND: {
                if (!h.bound_plies.has_value()) {
                    return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                        "value_upper_bound requires bound_plies");
                }
                const uint32_t u = *h.bound_plies;
                if (u == 0 || (u % 2u) == 0u || u > 0xFFFFFFFEu) {
                    return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                        "value_upper_bound needs odd 1..UINT32_MAX-2");
                }
                break;
            }
            case CertificateKind::VALUE_LOWER_BOUND: {
                if (!h.bound_plies.has_value()) {
                    return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                        "value_lower_bound requires bound_plies");
                }
                if (*h.bound_plies > 0xFFFFFFFEu) {
                    return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                        "value_lower_bound bound_plies exceeds UINT32_MAX-1");
                }
                break;
            }
        }
    }

    // claim_scope
    {
        std::string s;
        if (!string_field(root, "claim_scope", s)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing claim_scope");
        }
        if (s == "positional_and_history") {
            h.claim_scope = ClaimScope::POSITIONAL_AND_HISTORY;
        } else if (s == "conditional_on_initial_history") {
            h.claim_scope = ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY;
        } else {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "unknown claim_scope: " + s);
        }
        const bool has_history = !h.initial_history_moves.empty();
        if (has_history && h.claim_scope == ClaimScope::POSITIONAL_AND_HISTORY) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "nonempty initial history requires conditional claim_scope");
        }
        if (!has_history && h.claim_scope == ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "empty initial history requires positional claim_scope");
        }
        if (h.certificate_kind == CertificateKind::NO_MATE && has_history) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "no_mate certificate cannot carry initial history");
        }
    }

    // Initial SFEN + history replay (5 conditions of PROOF_MODEL §1.2).
    Position start;
    std::string sfen_err;
    if (!parse_sfen_strict(h.initial_sfen, start, sfen_err)) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "invalid initial_sfen: " + sfen_err);
    }
    if (!apply_remaining_hand(start, defender, sfen_err)) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "piece count exceeds total: " + sfen_err);
    }

    HistoryReplay replay;
    replay.positions.push_back(start);
    replay.keys.push_back(exact_key(start));
    for (const std::string& mv : h.initial_history_moves) {
        const std::vector<std::string> legal = legal_general_moves(replay.positions.back());
        bool found = false;
        for (const std::string& candidate : legal) {
            if (candidate == mv) {
                found = true;
                break;
            }
        }
        if (!found) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "illegal initial_history move: " + mv);
        }
        Position next;
        if (!apply_usi_move(replay.positions.back(), mv, next)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "unreplayable initial_history move: " + mv);
        }
        replay.positions.push_back(next);
        replay.keys.push_back(exact_key(next));
    }

    const std::size_t r = h.initial_history_moves.size();
    for (std::size_t i = 0; i < r; ++i) {
        if (legal_general_moves(replay.positions[i]).empty()) {
            return fail_invalid(VerificationFailureKind::HISTORY_REVISIT,
                                "terminal position inside initial history prefix");
        }
    }
    if (prefix_has_repetition(replay.keys, r, h.ruleset.history_contract)) {
        return fail_invalid(VerificationFailureKind::HISTORY_REVISIT,
                            "repetition inside initial history prefix");
    }
    replay.root_repeats_prefix = root_repeats_prefix(replay.keys, r, h.ruleset.history_contract);

    const Position& root_pos = replay.positions.back();
    if (root_pos.side != attacker) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "attacker does not match initial root side to move");
    }
    if (in_check(root_pos, defender)) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "defender is already in check at the root");
    }
    {
        const int atk_kings = count_kings(root_pos, attacker);
        const int def_kings = count_kings(root_pos, defender);
        if (h.ruleset.king_mode == KingMode::SINGLE_KING) {
            if (atk_kings != 0 || def_kings != 1) {
                return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                    "single_king invariant violated");
            }
        } else if (atk_kings != 1 || def_kings != 1) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "dual_king invariant violated");
        }
    }

    // (4) DAG payload
    const Value* dag = root.find("dag");
    if (dag == nullptr || !dag->is(Value::Type::Object)) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "missing dag object");
    }
    {
        std::string bad;
        if (!only_keys(*dag, {"root", "nodes"}, bad)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "unknown dag field: " + bad);
        }
    }
    ProofDag& pd = cert.dag;
    if (!u32_field(*dag, "root", pd.root)) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "missing or invalid dag.root");
    }
    const Value* nodes = dag->find("nodes");
    if (nodes == nullptr || !nodes->is(Value::Type::Array) || nodes->array.empty()) {
        return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                            "dag.nodes must be a nonempty array");
    }
    for (std::size_t i = 0; i < nodes->array.size(); ++i) {
        const Value& nv = nodes->array[i];
        if (!nv.is(Value::Type::Object)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "dag node must be an object");
        }
        std::string bad;
        if (!only_keys(nv, {"id", "kind", "path_dependent", "edges"}, bad)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "unknown node field: " + bad);
        }
        DagNode node;
        uint32_t id = 0;
        if (!u32_field(nv, "id", id)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing or invalid node id");
        }
        if (id != static_cast<uint32_t>(i)) {
            return fail_invalid(VerificationFailureKind::NODE_ID_OUT_OF_RANGE,
                                "node id does not match array index");
        }
        node.id = id;
        std::string kind_s;
        if (!string_field(nv, "kind", kind_s)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing node kind");
        }
        if (!dag_kind_from(kind_s, node.kind)) {
            return fail_unknown(VerificationFailureKind::UNSUPPORTED_PROOF_RULE,
                                "unknown proof rule kind: " + kind_s);
        }
        const Value* pdep = nv.find("path_dependent");
        if (pdep == nullptr || !pdep->is(Value::Type::Bool)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing or non-bool path_dependent");
        }
        node.path_dependent = pdep->boolean;
        const Value* edges = nv.find("edges");
        if (edges == nullptr || !edges->is(Value::Type::Array)) {
            return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                "missing edges array");
        }
        for (const Value& ev : edges->array) {
            if (!ev.is(Value::Type::Object)) {
                return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                    "edge must be an object");
            }
            if (!only_keys(ev, {"move", "child"}, bad)) {
                return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                    "unknown edge field: " + bad);
            }
            DagEdge edge;
            if (!string_field(ev, "move", edge.move)) {
                return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                    "missing edge move");
            }
            if (!u32_field(ev, "child", edge.child)) {
                return fail_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                    "missing or invalid edge child");
            }
            node.edges.push_back(std::move(edge));
        }
        pd.nodes.push_back(std::move(node));
    }

    // Condition 5 (root Q_r duplicates the prefix) needs the parsed root kind.
    if (replay.root_repeats_prefix) {
        const bool allowed = h.certificate_kind == CertificateKind::VALUE_LOWER_BOUND &&
                             pd.root < pd.nodes.size() &&
                             pd.nodes[pd.root].kind == DagNodeKind::REPETITION;
        if (!allowed) {
            return fail_invalid(VerificationFailureKind::HISTORY_REVISIT,
                                "root position repeats the initial history prefix");
        }
    }

    CertificateParseResult ok;
    ok.certificate = std::move(cert);
    return ok;
}

namespace {

Value make_string(const std::string& s) {
    Value v;
    v.type = Value::Type::String;
    v.text = s;
    return v;
}

Value make_number(uint32_t n) {
    Value v;
    v.type = Value::Type::Number;
    v.text = std::to_string(n);
    return v;
}

Value make_bool(bool b) {
    Value v;
    v.type = Value::Type::Bool;
    v.boolean = b;
    return v;
}

Value make_null() {
    Value v;
    v.type = Value::Type::Null;
    return v;
}

void add(Value& obj, const char* key, Value v) {
    obj.object.emplace_back(key, std::move(v));
}

Value make_array() {
    Value v;
    v.type = Value::Type::Array;
    return v;
}

} // namespace

std::string serialize_certificate_json(const Certificate& c) {
    Value root;
    root.type = Value::Type::Object;
    add(root, "format_version", make_string(c.header.format_version));
    add(root, "certificate_kind", make_string(cert_kind_str(c.header.certificate_kind)));

    Value ruleset;
    ruleset.type = Value::Type::Object;
    add(ruleset, "king_mode",
        make_string(c.header.ruleset.king_mode == KingMode::SINGLE_KING ? "single_king"
                                                                       : "dual_king"));
    add(ruleset, "defender_hand_mode",
        make_string(c.header.ruleset.defender_hand_mode == DefenderHandMode::REMAINING
                        ? "remaining"
                        : "explicit"));
    add(ruleset, "history_contract",
        make_string(c.header.ruleset.history_contract == HistoryContract::CONTRACT_B
                        ? "contract_b"
                        : "contract_a"));
    add(ruleset, "mudaai_mode", make_string(c.header.ruleset.mudaai_mode));
    add(ruleset, "uchifuzume", make_string(c.header.ruleset.uchifuzume));
    add(root, "ruleset", std::move(ruleset));

    add(root, "initial_sfen", make_string(c.header.initial_sfen));
    Value history = make_array();
    for (const std::string& m : c.header.initial_history_moves) {
        history.array.push_back(make_string(m));
    }
    add(root, "initial_history_moves", std::move(history));
    add(root, "attacker", make_string(c.header.attacker));
    add(root, "bound_plies",
        c.header.bound_plies.has_value() ? make_number(*c.header.bound_plies) : make_null());
    add(root, "claim", make_string(c.header.claim));

    Value dag;
    dag.type = Value::Type::Object;
    add(dag, "root", make_number(c.dag.root));
    Value nodes = make_array();
    for (const DagNode& n : c.dag.nodes) {
        Value nv;
        nv.type = Value::Type::Object;
        add(nv, "id", make_number(n.id));
        add(nv, "kind", make_string(kind_str(n.kind)));
        add(nv, "path_dependent", make_bool(n.path_dependent));
        Value edges = make_array();
        for (const DagEdge& e : n.edges) {
            Value ev;
            ev.type = Value::Type::Object;
            add(ev, "move", make_string(e.move));
            add(ev, "child", make_number(e.child));
            edges.array.push_back(std::move(ev));
        }
        add(nv, "edges", std::move(edges));
        nodes.array.push_back(std::move(nv));
    }
    add(dag, "nodes", std::move(nodes));
    add(root, "dag", std::move(dag));

    add(root, "claim_scope",
        make_string(c.header.claim_scope == ClaimScope::POSITIONAL_AND_HISTORY
                        ? "positional_and_history"
                        : "conditional_on_initial_history"));

    std::string out;
    json::write(root, out);
    out.push_back('\n');
    return out;
}

bool certificate_equal(const Certificate& a, const Certificate& b) {
    if (a.header.format_version != b.header.format_version) return false;
    if (a.header.certificate_kind != b.header.certificate_kind) return false;
    if (a.header.ruleset.king_mode != b.header.ruleset.king_mode) return false;
    if (a.header.ruleset.defender_hand_mode != b.header.ruleset.defender_hand_mode) return false;
    if (a.header.ruleset.history_contract != b.header.ruleset.history_contract) return false;
    if (a.header.ruleset.mudaai_mode != b.header.ruleset.mudaai_mode) return false;
    if (a.header.ruleset.uchifuzume != b.header.ruleset.uchifuzume) return false;
    if (a.header.initial_sfen != b.header.initial_sfen) return false;
    if (a.header.initial_history_moves != b.header.initial_history_moves) return false;
    if (a.header.attacker != b.header.attacker) return false;
    if (a.header.bound_plies != b.header.bound_plies) return false;
    if (a.header.claim != b.header.claim) return false;
    if (a.header.claim_scope != b.header.claim_scope) return false;
    if (a.dag.root != b.dag.root) return false;
    if (a.dag.nodes.size() != b.dag.nodes.size()) return false;
    for (std::size_t i = 0; i < a.dag.nodes.size(); ++i) {
        const DagNode& x = a.dag.nodes[i];
        const DagNode& y = b.dag.nodes[i];
        if (x.id != y.id || x.kind != y.kind || x.path_dependent != y.path_dependent) return false;
        if (x.edges.size() != y.edges.size()) return false;
        for (std::size_t j = 0; j < x.edges.size(); ++j) {
            if (x.edges[j].move != y.edges[j].move) return false;
            if (x.edges[j].child != y.edges[j].child) return false;
        }
    }
    return true;
}

} // namespace kagero::proof
