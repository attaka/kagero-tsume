#include "proof/completeness_cert.hpp"

#include "proof/json_value.hpp"
#include "proof/sha256.hpp"
#include "proof/verifier.hpp"

#include <chrono>
#include <cstdio>
#include <set>
#include <utility>

namespace kagero::proof::completeness {

namespace {

using namespace json_detail;
using nominal::Interval;
using nominal::IntervalStatus;
using nominal::NominalBundle;
using nominal::PairProofs;
using nominal::PairRecord;
using nominal::PairVerdict;
using nominal::ProofRef;
using nominal::Reason;

bool is_lower_sha256_hex(const std::string& h) {
    return h.size() == 64 && h.find_first_not_of("0123456789abcdef") == std::string::npos;
}

bool is_core_v1_ruleset(const Ruleset& r) {
    const Ruleset c = Ruleset::core_v1();
    return r.king_mode == c.king_mode &&
           r.defender_hand_mode == c.defender_hand_mode &&
           r.history_contract == c.history_contract &&
           r.mudaai_mode == c.mudaai_mode &&
           r.uchifuzume == c.uchifuzume;
}

std::string jstr(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20u) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
    return out;
}

std::string jopt_u32(const std::optional<uint32_t>& v) { return v ? std::to_string(*v) : "null"; }
std::string jopt_str(const std::optional<std::string>& v) { return v ? jstr(*v) : "null"; }
std::string jbool(bool v) { return v ? "true" : "false"; }
std::string jinterval(const Interval& iv) { return "[" + jopt_u32(iv.lb) + "," + jopt_u32(iv.ub) + "]"; }

std::string jstr_vec(const std::vector<std::string>& v) {
    std::string s = "[";
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) s += ",";
        s += jstr(v[i]);
    }
    return s + "]";
}

std::string jrefs(const std::vector<ProofRef>& refs) {
    std::string s = "[";
    for (size_t i = 0; i < refs.size(); ++i) {
        if (i) s += ",";
        s += "{\"move\":" + jstr(refs[i].move) + ",\"proof\":" + jstr(refs[i].proof) + "}";
    }
    return s + "]";
}

// Canonical JSON for a single dehydrated evaluation entry (kagero.bundle.v1 fields without format_version/proofs).
std::string eval_to_json(const NominalBundle& b) {
    std::string s = "{";
    s += "\"root_sfen\":" + jstr(b.root_sfen) + ",";
    s += "\"attacker\":" + jstr(b.attacker == Color::BLACK ? "black" : "white") + ",";
    if (b.root_move.has_value()) s += "\"root_move\":" + jstr(*b.root_move) + ",";
    s += "\"strict\":{\"proof\":" + jstr(b.strict_proof) + ",\"ub\":" + jopt_u32(b.strict_ub) + "},";
    s += "\"nominal\":{\"status\":" + jstr(nominal::to_string(b.status)) + ",\"lb\":" + jopt_u32(b.nominal.lb) +
         ",\"ub\":" + jopt_u32(b.nominal.ub) + ",\"reason\":" + jstr(nominal::to_string(b.reason)) +
         ",\"ub_proof\":" + jopt_str(b.ub_proof) + ",\"lb_proof\":" + jopt_str(b.lb_proof) + "},";
    s += "\"records\":[";
    for (size_t i = 0; i < b.records.size(); ++i) {
        const auto& r = b.records[i];
        if (i) s += ",";
        s += "{\"pair_id\":" + jstr(r.pair_id) + ",\"parent_sfen\":" + jstr(r.parent_sfen) +
             ",\"interposition\":" + jstr(r.interposition) + ",\"capture\":" + jstr(r.capture) +
             ",\"v_base\":" + jinterval(r.v_base) + ",\"v_pair\":" + jinterval(r.v_pair) +
             ",\"verdict\":" + jstr(nominal::to_string(r.verdict)) + ",\"reason\":" + jstr(nominal::to_string(r.reason)) +
             ",\"proofs\":{\"base_ub\":" + jrefs(r.proofs.base_ub) + ",\"pair_ub\":" + jrefs(r.proofs.pair_ub) +
             ",\"after_capture\":" + jopt_str(r.proofs.after_capture) + ",\"pair_lb\":" + jopt_str(r.proofs.pair_lb) +
             ",\"base_lb\":" + jopt_str(r.proofs.base_lb) + "}}";
    }
    s += "]}";
    return s;
}

bool parse_finding_kind(const std::string& s, FindingKind& out) {
    for (FindingKind k : ALL_FINDING_KINDS) {
        if (s == to_string(k)) {
            out = k;
            return true;
        }
    }
    return false;
}

bool parse_surplus_policy(const std::string& s, SurplusPolicy& out) {
    if (s == "defect") { out = SurplusPolicy::defect; return true; }
    if (s == "note") { out = SurplusPolicy::note; return true; }
    return false;
}

bool parse_status(const std::string& s, Status& out) {
    if (s == "Complete") { out = Status::Complete; return true; }
    if (s == "CompleteWithNotes") { out = Status::CompleteWithNotes; return true; }
    if (s == "Incomplete") { out = Status::Incomplete; return true; }
    if (s == "Unknown") { out = Status::Unknown; return true; }
    return false;
}

bool parse_unknown_reason(const std::string& s, UnknownReason& out) {
    if (s == "none") { out = UnknownReason::none; return true; }
    if (s == "budget_exhausted") { out = UnknownReason::budget_exhausted; return true; }
    if (s == "nominal_gap") { out = UnknownReason::nominal_gap; return true; }
    if (s == "unsupported_ruleset") { out = UnknownReason::unsupported_ruleset; return true; }
    if (s == "proof_missing") { out = UnknownReason::proof_missing; return true; }
    if (s == "verification_failed") { out = UnknownReason::verification_failed; return true; }
    return false;
}

bool parse_interval_status(const std::string& s, IntervalStatus& out) {
    if (s == "CERTIFIED") { out = IntervalStatus::CERTIFIED; return true; }
    if (s == "UB_ONLY") { out = IntervalStatus::UB_ONLY; return true; }
    if (s == "LB_ONLY") { out = IntervalStatus::LB_ONLY; return true; }
    if (s == "GAP") { out = IntervalStatus::GAP; return true; }
    if (s == "UNKNOWN") { out = IntervalStatus::UNKNOWN; return true; }
    return false;
}

bool parse_pair_verdict(const std::string& s, PairVerdict& out) {
    if (s == "YES") { out = PairVerdict::YES; return true; }
    if (s == "NO") { out = PairVerdict::NO; return true; }
    if (s == "UNKNOWN") { out = PairVerdict::UNKNOWN; return true; }
    return false;
}

bool parse_nominal_reason(const std::string& s, Reason& out) {
    if (s == "none") { out = Reason::NONE; return true; }
    if (s == "node_limit") { out = Reason::NODE_LIMIT; return true; }
    if (s == "time_limit") { out = Reason::TIME_LIMIT; return true; }
    if (s == "external_stop") { out = Reason::EXTERNAL_STOP; return true; }
    if (s == "nominal_budget_exhausted") { out = Reason::NOMINAL_BUDGET_EXHAUSTED; return true; }
    if (s == "nominal_disabled") { out = Reason::NOMINAL_DISABLED; return true; }
    if (s == "path_dependent") { out = Reason::PATH_DEPENDENT; return true; }
    if (s == "out_of_scope") { out = Reason::OUT_OF_SCOPE; return true; }
    if (s == "verification_failed") { out = Reason::VERIFICATION_FAILED; return true; }
    return false;
}

struct CompletenessReader {
    std::string err;

    bool fields_only(const JsonObject& o, std::initializer_list<const char*> allowed) {
        std::set<std::string> seen;
        for (const auto& m : o) {
            if (!seen.insert(m.first).second) {
                err = "duplicate field: " + m.first;
                return false;
            }
            bool ok = false;
            for (const char* a : allowed) ok = ok || (m.first == a);
            if (!ok) {
                err = "unknown field: " + m.first;
                return false;
            }
        }
        return true;
    }

    const JsonValue* get(const JsonObject& o, const char* k) {
        for (const auto& m : o) {
            if (m.first == k) return &m.second;
        }
        err = std::string("missing field: ") + k;
        return nullptr;
    }

    const JsonValue* opt(const JsonObject& o, const char* k) {
        for (const auto& m : o) {
            if (m.first == k) return &m.second;
        }
        return nullptr;
    }

    bool str(const JsonObject& o, const char* k, std::string& out) {
        const JsonValue* v = get(o, k);
        if (!v) return false;
        if (!v->is_str()) { err = std::string(k) + " must be string"; return false; }
        out = std::get<std::string>(v->data);
        return true;
    }

    bool opt_str(const JsonObject& o, const char* k, std::optional<std::string>& out) {
        const JsonValue* v = get(o, k);
        if (!v) return false;
        if (v->is_null()) { out.reset(); return true; }
        if (!v->is_str()) { err = std::string(k) + " must be string or null"; return false; }
        out = std::get<std::string>(v->data);
        return true;
    }

    bool opt_u32(const JsonObject& o, const char* k, std::optional<uint32_t>& out) {
        const JsonValue* v = get(o, k);
        if (!v) return false;
        if (v->is_null()) { out.reset(); return true; }
        auto u = v->as_u32();
        if (!u) { err = std::string(k) + " must be u32 or null"; return false; }
        out = *u;
        return true;
    }

    bool u64(const JsonObject& o, const char* k, uint64_t& out) {
        const JsonValue* v = get(o, k);
        if (!v) return false;
        auto u = v->as_u64();
        if (!u) { err = std::string(k) + " must be u64"; return false; }
        out = *u;
        return true;
    }

    bool boolean(const JsonObject& o, const char* k, bool& out) {
        const JsonValue* v = get(o, k);
        if (!v) return false;
        if (!v->is_bool()) { err = std::string(k) + " must be bool"; return false; }
        out = std::get<bool>(v->data);
        return true;
    }

    bool str_vec(const JsonObject& o, const char* k, std::vector<std::string>& out) {
        const JsonValue* v = get(o, k);
        if (!v) return false;
        if (!v->is_arr()) { err = std::string(k) + " must be array"; return false; }
        out.clear();
        for (const auto& elem : std::get<JsonArray>(v->data)) {
            if (!elem.is_str()) { err = std::string(k) + " elements must be strings"; return false; }
            out.push_back(std::get<std::string>(elem.data));
        }
        return true;
    }

    bool interval(const JsonObject& o, const char* k, Interval& out) {
        const JsonValue* v = get(o, k);
        if (!v) return false;
        if (!v->is_arr()) { err = std::string(k) + " must be [lb, ub]"; return false; }
        const auto& arr = std::get<JsonArray>(v->data);
        if (arr.size() != 2) { err = std::string(k) + " must have length 2"; return false; }
        auto read_end = [&](const JsonValue& e, std::optional<uint32_t>& dst) {
            if (e.is_null()) { dst.reset(); return true; }
            auto u = e.as_u32();
            if (!u) { err = std::string(k) + " element must be u32 or null"; return false; }
            dst = *u;
            return true;
        };
        return read_end(arr[0], out.lb) && read_end(arr[1], out.ub);
    }

    bool refs(const JsonObject& o, const char* k, std::vector<ProofRef>& out) {
        const JsonValue* v = get(o, k);
        if (!v) return false;
        if (!v->is_arr()) { err = std::string(k) + " must be array"; return false; }
        out.clear();
        for (const auto& elem : std::get<JsonArray>(v->data)) {
            if (!elem.is_obj()) { err = std::string(k) + " element must be object"; return false; }
            const auto& eo = std::get<JsonObject>(elem.data);
            if (!fields_only(eo, {"move", "proof"})) return false;
            ProofRef pr;
            if (!str(eo, "move", pr.move) || !str(eo, "proof", pr.proof)) return false;
            out.push_back(std::move(pr));
        }
        return true;
    }

    bool parse_eval(const JsonObject& o, NominalBundle& b) {
        if (!fields_only(o, {"root_sfen", "attacker", "root_move", "strict", "nominal", "records"})) return false;
        std::string atk;
        if (!str(o, "root_sfen", b.root_sfen) || !str(o, "attacker", atk)) return false;
        if (atk == "black") b.attacker = Color::BLACK;
        else if (atk == "white") b.attacker = Color::WHITE;
        else { err = "invalid evaluation attacker: " + atk; return false; }

        if (const JsonValue* rm = opt(o, "root_move")) {
            if (!rm->is_str()) { err = "evaluation root_move must be string"; return false; }
            b.root_move = std::get<std::string>(rm->data);
        } else {
            b.root_move.reset();
        }

        const JsonValue* sv = get(o, "strict");
        if (!sv || !sv->is_obj()) { if (sv) err = "strict must be object"; return false; }
        const auto& so = std::get<JsonObject>(sv->data);
        if (!fields_only(so, {"proof", "ub"})) return false;
        if (!str(so, "proof", b.strict_proof) || !opt_u32(so, "ub", b.strict_ub)) return false;

        const JsonValue* nv = get(o, "nominal");
        if (!nv || !nv->is_obj()) { if (nv) err = "nominal must be object"; return false; }
        const auto& no = std::get<JsonObject>(nv->data);
        if (!fields_only(no, {"status", "lb", "ub", "reason", "ub_proof", "lb_proof"})) return false;
        std::string st_s, rs_s;
        if (!str(no, "status", st_s) || !opt_u32(no, "lb", b.nominal.lb) || !opt_u32(no, "ub", b.nominal.ub) ||
            !str(no, "reason", rs_s) || !opt_str(no, "ub_proof", b.ub_proof) || !opt_str(no, "lb_proof", b.lb_proof)) {
            return false;
        }
        if (!parse_interval_status(st_s, b.status)) { err = "invalid nominal status: " + st_s; return false; }
        if (!parse_nominal_reason(rs_s, b.reason)) { err = "invalid nominal reason: " + rs_s; return false; }

        const JsonValue* rv = get(o, "records");
        if (!rv || !rv->is_arr()) { if (rv) err = "records must be array"; return false; }
        b.records.clear();
        for (const auto& elem : std::get<JsonArray>(rv->data)) {
            if (!elem.is_obj()) { err = "record must be object"; return false; }
            const auto& ro = std::get<JsonObject>(elem.data);
            if (!fields_only(ro, {"pair_id", "parent_sfen", "interposition", "capture", "v_base", "v_pair",
                                  "verdict", "reason", "proofs"})) return false;
            PairRecord pr;
            std::string pv_s, rr_s;
            if (!str(ro, "pair_id", pr.pair_id) || !str(ro, "parent_sfen", pr.parent_sfen) ||
                !str(ro, "interposition", pr.interposition) || !str(ro, "capture", pr.capture) ||
                !interval(ro, "v_base", pr.v_base) || !interval(ro, "v_pair", pr.v_pair) ||
                !str(ro, "verdict", pv_s) || !str(ro, "reason", rr_s)) {
                return false;
            }
            if (!parse_pair_verdict(pv_s, pr.verdict)) { err = "invalid pair verdict: " + pv_s; return false; }
            if (!parse_nominal_reason(rr_s, pr.reason)) { err = "invalid pair reason: " + rr_s; return false; }
            const JsonValue* pv = get(ro, "proofs");
            if (!pv || !pv->is_obj()) { if (pv) err = "record.proofs must be object"; return false; }
            const auto& po = std::get<JsonObject>(pv->data);
            if (!fields_only(po, {"base_ub", "pair_ub", "after_capture", "pair_lb", "base_lb"})) return false;
            if (!refs(po, "base_ub", pr.proofs.base_ub) || !refs(po, "pair_ub", pr.proofs.pair_ub) ||
                !opt_str(po, "after_capture", pr.proofs.after_capture) ||
                !opt_str(po, "pair_lb", pr.proofs.pair_lb) || !opt_str(po, "base_lb", pr.proofs.base_lb)) {
                return false;
            }
            b.records.push_back(std::move(pr));
        }
        b.proofs.clear();
        return true;
    }
};

void collect_bundle_proof_refs(const NominalBundle& b, std::set<std::string>& out) {
    if (!b.strict_proof.empty()) out.insert(b.strict_proof);
    if (b.ub_proof) out.insert(*b.ub_proof);
    if (b.lb_proof) out.insert(*b.lb_proof);
    for (const auto& r : b.records) {
        for (const auto& x : r.proofs.base_ub) out.insert(x.proof);
        for (const auto& x : r.proofs.pair_ub) out.insert(x.proof);
        if (r.proofs.after_capture) out.insert(*r.proofs.after_capture);
        if (r.proofs.pair_lb) out.insert(*r.proofs.pair_lb);
        if (r.proofs.base_lb) out.insert(*r.proofs.base_lb);
    }
}

bool findings_match(const std::vector<Finding>& claimed, const std::vector<Finding>& derived) {
    if (claimed.size() != derived.size()) return false;
    for (size_t i = 0; i < claimed.size(); ++i) {
        if (claimed[i].path != derived[i].path || claimed[i].move != derived[i].move ||
            claimed[i].kind != derived[i].kind || claimed[i].cert_sha256 != derived[i].cert_sha256) {
            return false;
        }
    }
    return true;
}

bool unknown_branches_match(const std::vector<UnknownBranch>& claimed, const std::vector<UnknownBranch>& derived) {
    if (claimed.size() != derived.size()) return false;
    for (size_t i = 0; i < claimed.size(); ++i) {
        if (claimed[i].path != derived[i].path || claimed[i].reason != derived[i].reason) return false;
    }
    return true;
}

}  // namespace

CompletenessCertificate build_completeness_certificate(const WalkRequest& req,
                                                       const WalkResult& walk_result,
                                                       SurplusPolicy policy) {
    CompletenessCertificate cert;
    cert.root_sfen = req.root_sfen;
    cert.attacker = req.attacker;
    cert.ruleset = req.ruleset;
    cert.surplus_policy = policy;
    cert.main_pv = req.main_pv;
    cert.verdict = judge(walk_result.findings, walk_result.unknown_branches, walk_result.coverage_complete, policy,
                         walk_result.two_kings, walk_result.coverage);
    cert.coverage_complete = walk_result.coverage_complete;
    cert.two_kings = walk_result.two_kings;
    cert.findings = walk_result.findings;
    cert.unknown_branches = walk_result.unknown_branches;

    for (const auto& [h, raw] : walk_result.evidence) {
        cert.proofs[h] = raw;
    }
    for (const auto& [key, b] : walk_result.verified_bundles) {
        for (const auto& [h, raw] : b.proofs) {
            cert.proofs[h] = raw;
        }
        NominalBundle dehydrated = b;
        dehydrated.proofs.clear();
        const std::string eval_sha = sha256_hex(eval_to_json(dehydrated));
        cert.evaluations[eval_sha] = std::move(dehydrated);
    }
    return cert;
}

std::string completeness_to_json(const CompletenessCertificate& cert) {
    std::string s = "{\n";
    s += "\"format_version\":" + jstr(COMPLETENESS_FORMAT_V1) + ",\n";
    s += "\"root_sfen\":" + jstr(cert.root_sfen) + ",\n";
    s += "\"attacker\":" + jstr(cert.attacker == Color::BLACK ? "black" : "white") + ",\n";
    s += "\"ruleset\":" + jstr(is_core_v1_ruleset(cert.ruleset) ? "core_v1" : "unsupported") + ",\n";
    s += "\"surplus_policy\":" + jstr(to_string(cert.surplus_policy)) + ",\n";
    s += "\"main_pv\":" + jstr_vec(cert.main_pv) + ",\n";
    s += "\"verdict\":{\"status\":" + jstr(to_string(cert.verdict.status)) +
         ",\"reason\":" + jstr(to_string(cert.verdict.reason)) +
         ",\"defects\":" + std::to_string(cert.verdict.defects) +
         ",\"notes\":" + std::to_string(cert.verdict.notes) +
         ",\"unknown\":" + std::to_string(cert.verdict.unknown) +
         ",\"coverage\":{\"attacker_nodes\":" + std::to_string(cert.verdict.coverage.attacker_nodes) +
         ",\"defender_nodes\":" + std::to_string(cert.verdict.coverage.defender_nodes) + "}" +
         ",\"coverage_complete\":" + jbool(cert.coverage_complete) +
         ",\"two_kings\":" + jbool(cert.two_kings) + "},\n";

    s += "\"findings\":[";
    for (size_t i = 0; i < cert.findings.size(); ++i) {
        const auto& f = cert.findings[i];
        s += (i ? ",\n" : "\n");
        s += "{\"path\":" + jstr_vec(f.path) + ",\"move\":" + jstr(f.move) +
             ",\"kind\":" + jstr(to_string(f.kind)) + ",\"cert_sha256\":" + jopt_str(f.cert_sha256) + "}";
    }
    s += cert.findings.empty() ? "],\n" : "\n],\n";

    s += "\"unknown_branches\":[";
    for (size_t i = 0; i < cert.unknown_branches.size(); ++i) {
        const auto& u = cert.unknown_branches[i];
        s += (i ? ",\n" : "\n");
        s += "{\"path\":" + jstr_vec(u.path) + ",\"reason\":" + jstr(to_string(u.reason)) + "}";
    }
    s += cert.unknown_branches.empty() ? "],\n" : "\n],\n";

    s += "\"evaluations\":{";
    size_t ei = 0;
    for (const auto& [eh, eb] : cert.evaluations) {
        s += (ei++ ? ",\n" : "\n");
        s += jstr(eh) + ":" + eval_to_json(eb);
    }
    s += cert.evaluations.empty() ? "},\n" : "\n},\n";

    s += "\"proofs\":{";
    size_t pi = 0;
    for (const auto& [ph, raw] : cert.proofs) {
        s += (pi++ ? ",\n" : "\n");
        s += jstr(ph) + ":" + jstr(raw);
    }
    s += cert.proofs.empty() ? "}\n" : "\n}\n";
    s += "}\n";
    return s;
}

VerificationResult parse_completeness_json(const std::string& text,
                                           CompletenessCertificate& out,
                                           const VerifyBudget& budget) {
    out = CompletenessCertificate{};
    JsonValue root;
    std::string err;
    JsonParser parser(text, budget);
    if (!parser.parse(root, err)) {
        const auto fk = parser.failure_kind();
        if (fk == VerificationFailureKind::VERIFY_MEMORY_LIMIT ||
            fk == VerificationFailureKind::VERIFY_TIME_LIMIT ||
            fk == VerificationFailureKind::VERIFY_EXTERNAL_STOP) {
            return VerificationResult::make_failure(fk, err);
        }
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, err);
    }
    if (!root.is_obj()) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                "completeness JSON root must be object");
    }

    const auto& ro = std::get<JsonObject>(root.data);
    CompletenessReader rd;

    // Check format_version first so newer versions return UNKNOWN(UNSUPPORTED_FORMAT_VERSION).
    std::string fmt;
    if (!rd.str(ro, "format_version", fmt)) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, rd.err);
    }
    if (fmt != COMPLETENESS_FORMAT_V1) {
        return VerificationResult::make_failure(VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION,
                                                "unsupported completeness format_version: " + fmt);
    }

    if (!rd.fields_only(ro, {"format_version", "root_sfen", "attacker", "ruleset", "surplus_policy",
                             "main_pv", "verdict", "findings", "unknown_branches", "evaluations", "proofs"})) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, rd.err);
    }

    std::string atk_s, ruleset_s, policy_s;
    if (!rd.str(ro, "root_sfen", out.root_sfen) || !rd.str(ro, "attacker", atk_s) ||
        !rd.str(ro, "ruleset", ruleset_s) || !rd.str(ro, "surplus_policy", policy_s) ||
        !rd.str_vec(ro, "main_pv", out.main_pv)) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, rd.err);
    }
    if (atk_s == "black") out.attacker = Color::BLACK;
    else if (atk_s == "white") out.attacker = Color::WHITE;
    else {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                "invalid attacker: " + atk_s);
    }
    if (ruleset_s != "core_v1") {
        return VerificationResult::make_failure(VerificationFailureKind::UNSUPPORTED_PROFILE,
                                                "unsupported completeness ruleset: " + ruleset_s);
    }
    out.ruleset = Ruleset::core_v1();
    if (!parse_surplus_policy(policy_s, out.surplus_policy)) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                "invalid surplus_policy: " + policy_s);
    }

    // verdict
    const JsonValue* vv = rd.get(ro, "verdict");
    if (!vv || !vv->is_obj()) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                vv ? "verdict must be object" : rd.err);
    }
    const auto& vo = std::get<JsonObject>(vv->data);
    if (!rd.fields_only(vo, {"status", "reason", "defects", "notes", "unknown", "coverage",
                             "coverage_complete", "two_kings"})) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, rd.err);
    }
    std::string vst_s, vrs_s;
    uint64_t def_n = 0, note_n = 0, unk_n = 0;
    if (!rd.str(vo, "status", vst_s) || !rd.str(vo, "reason", vrs_s) || !rd.u64(vo, "defects", def_n) ||
        !rd.u64(vo, "notes", note_n) || !rd.u64(vo, "unknown", unk_n) ||
        !rd.boolean(vo, "coverage_complete", out.coverage_complete) ||
        !rd.boolean(vo, "two_kings", out.two_kings)) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, rd.err);
    }
    if (!parse_status(vst_s, out.verdict.status) || !parse_unknown_reason(vrs_s, out.verdict.reason)) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                "invalid verdict status/reason");
    }
    out.verdict.defects = static_cast<size_t>(def_n);
    out.verdict.notes = static_cast<size_t>(note_n);
    out.verdict.unknown = static_cast<size_t>(unk_n);

    const JsonValue* cv = rd.get(vo, "coverage");
    if (!cv || !cv->is_obj()) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                cv ? "coverage must be object" : rd.err);
    }
    const auto& co = std::get<JsonObject>(cv->data);
    if (!rd.fields_only(co, {"attacker_nodes", "defender_nodes"}) ||
        !rd.u64(co, "attacker_nodes", out.verdict.coverage.attacker_nodes) ||
        !rd.u64(co, "defender_nodes", out.verdict.coverage.defender_nodes)) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, rd.err);
    }

    // findings
    const JsonValue* fv = rd.get(ro, "findings");
    if (!fv || !fv->is_arr()) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                fv ? "findings must be array" : rd.err);
    }
    for (const auto& elem : std::get<JsonArray>(fv->data)) {
        if (!elem.is_obj()) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                    "finding must be object");
        }
        const auto& fo = std::get<JsonObject>(elem.data);
        if (!rd.fields_only(fo, {"path", "move", "kind", "cert_sha256"})) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, rd.err);
        }
        Finding f;
        std::string kind_s;
        if (!rd.str_vec(fo, "path", f.path) || !rd.str(fo, "move", f.move) || !rd.str(fo, "kind", kind_s) ||
            !rd.opt_str(fo, "cert_sha256", f.cert_sha256)) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, rd.err);
        }
        if (!parse_finding_kind(kind_s, f.kind)) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                    "invalid finding kind: " + kind_s);
        }
        f.verified = false;  // Never trust serialized claims; verifier re-derives.
        out.findings.push_back(std::move(f));
    }

    // unknown_branches
    const JsonValue* uv = rd.get(ro, "unknown_branches");
    if (!uv || !uv->is_arr()) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                uv ? "unknown_branches must be array" : rd.err);
    }
    for (const auto& elem : std::get<JsonArray>(uv->data)) {
        if (!elem.is_obj()) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                    "unknown_branch must be object");
        }
        const auto& uo = std::get<JsonObject>(elem.data);
        if (!rd.fields_only(uo, {"path", "reason"})) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, rd.err);
        }
        UnknownBranch ub;
        std::string rs_s;
        if (!rd.str_vec(uo, "path", ub.path) || !rd.str(uo, "reason", rs_s)) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, rd.err);
        }
        if (!parse_unknown_reason(rs_s, ub.reason)) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                    "invalid unknown_branch reason: " + rs_s);
        }
        out.unknown_branches.push_back(std::move(ub));
    }

    // evaluations
    const JsonValue* ev = rd.get(ro, "evaluations");
    if (!ev || !ev->is_obj()) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                ev ? "evaluations must be object" : rd.err);
    }
    for (const auto& m : std::get<JsonObject>(ev->data)) {
        if (out.evaluations.count(m.first) != 0) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                    "duplicate evaluation key: " + m.first);
        }
        if (!m.second.is_obj()) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                    "evaluation entry must be object");
        }
        NominalBundle b;
        if (!rd.parse_eval(std::get<JsonObject>(m.second.data), b)) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, rd.err);
        }
        out.evaluations.emplace(m.first, std::move(b));
    }

    // proofs
    const JsonValue* pv = rd.get(ro, "proofs");
    if (!pv || !pv->is_obj()) {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                pv ? "proofs must be object" : rd.err);
    }
    for (const auto& m : std::get<JsonObject>(pv->data)) {
        if (out.proofs.count(m.first) != 0) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                    "duplicate proof key: " + m.first);
        }
        if (!m.second.is_str()) {
            return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                    "proof value must be JSON string");
        }
        out.proofs.emplace(m.first, std::get<std::string>(m.second.data));
    }

    return VerificationResult::make_valid();
}

CompletenessVerification verify_completeness(const CompletenessCertificate& cert,
                                             const VerifyBudget& budget,
                                             ProfileScope scope) {
    CompletenessVerification res;
    const auto start_tp = std::chrono::steady_clock::now();
    uint64_t ops_used = 0;
    uint64_t total_verified_nodes = 0;
    uint64_t total_verified_edges = 0;

    auto make_sub_budget = [&]() -> VerifyBudget {
        VerifyBudget sub = budget;
        if (budget.max_verify_nodes > 0) {
            sub.max_verify_nodes = (ops_used < budget.max_verify_nodes)
                                       ? (budget.max_verify_nodes - ops_used)
                                       : 1;
        }
        if (budget.max_time_ms > 0.0) {
            const double elapsed =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_tp).count();
            if (elapsed >= budget.max_time_ms) {
                sub.force_deadline_expired = true;
            } else {
                sub.max_time_ms = budget.max_time_ms - elapsed;
            }
        }
        return sub;
    };

    auto check_budget = [&](uint64_t add_ops) -> std::optional<VerificationResult> {
        if (add_ops > UINT64_MAX - ops_used) {
            ops_used = UINT64_MAX;
        } else {
            ops_used += add_ops;
        }
        if (budget.max_verify_nodes > 0 && ops_used > budget.max_verify_nodes) {
            return VerificationResult::make_failure(VerificationFailureKind::VERIFY_NODE_LIMIT,
                                                    "completeness verification exceeded max_verify_nodes");
        }
        if (budget.external_stop && budget.external_stop->load(std::memory_order_relaxed)) {
            return VerificationResult::make_failure(VerificationFailureKind::VERIFY_EXTERNAL_STOP,
                                                    "external_stop triggered during completeness verification");
        }
        if (budget.force_deadline_expired) {
            return VerificationResult::make_failure(VerificationFailureKind::VERIFY_TIME_LIMIT,
                                                    "completeness verification deadline expired");
        }
        if (budget.max_time_ms > 0.0) {
            const double elapsed =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_tp).count();
            if (elapsed > budget.max_time_ms) {
                return VerificationResult::make_failure(VerificationFailureKind::VERIFY_TIME_LIMIT,
                                                        "completeness verification exceeded max_time_ms");
            }
        }
        return std::nullopt;
    };

    if (auto lim = check_budget(0)) {
        res.overall = *lim;
        return res;
    }

    if (!is_core_v1_ruleset(cert.ruleset)) {
        res.overall = VerificationResult::make_failure(VerificationFailureKind::UNSUPPORTED_PROFILE,
                                                       "unsupported completeness ruleset");
        return res;
    }

    // 1. Verify every proof in top-level `proofs`: exact SHA-256 + canonical JSON.
    for (const auto& [h, raw] : cert.proofs) {
        if (auto lim = check_budget(1)) {
            res.overall = *lim;
            return res;
        }
        if (!is_lower_sha256_hex(h)) {
            res.overall = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                           "malformed proof sha256 key: " + h);
            return res;
        }
        if (sha256_hex(raw) != h) {
            res.overall = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                           "proof sha256 mismatch for key: " + h);
            return res;
        }
        ProofCertificate parsed;
        const VerifyBudget sub_budget = make_sub_budget();
        VerificationResult pr = parse_certificate_json(raw, parsed, scope, sub_budget);
        if (pr.status != VerificationStatus::VALID) {
            res.overall = pr;
            return res;
        }
        auto canonical = ProofStore::certificate_to_json(parsed);
        if (!canonical.has_value() || *canonical != raw) {
            res.overall = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                           "non-canonical certificate JSON for key: " + h);
            return res;
        }
        ++res.proofs_verified;
    }

    // 2. Verify every evaluation entry: SHA-256, hydrate from `proofs`, run independent verify_bundle().
    struct VerifiedEntry {
        NominalBundle hydrated;
        nominal::BundleVerification bv;
    };
    std::map<std::pair<std::string, std::optional<std::string>>, VerifiedEntry> verified_map;
    std::set<std::string> used_proofs;
    size_t hydrated_bytes = 0;

    for (const auto& [eh, eb] : cert.evaluations) {
        if (auto lim = check_budget(1)) {
            res.overall = *lim;
            return res;
        }
        if (!is_lower_sha256_hex(eh)) {
            res.overall = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                           "malformed evaluation sha256 key: " + eh);
            return res;
        }
        if (sha256_hex(eval_to_json(eb)) != eh) {
            res.overall = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                           "evaluation sha256 mismatch for key: " + eh);
            return res;
        }
        if (eb.attacker != cert.attacker) {
            res.overall = VerificationResult::make_failure(VerificationFailureKind::STATE_MISMATCH,
                                                           "evaluation attacker disagrees with completeness root");
            return res;
        }

        NominalBundle hydrated = eb;
        hydrated.proofs.clear();
        std::set<std::string> refs;
        collect_bundle_proof_refs(eb, refs);
        for (const auto& ref : refs) {
            auto pit = cert.proofs.find(ref);
            if (pit == cert.proofs.end()) {
                res.overall = VerificationResult::make_failure(VerificationFailureKind::MISSING_BRANCH,
                                                               "evaluation references missing proof: " + ref);
                return res;
            }
            if (budget.max_verify_bytes > 0) {
                if (pit->second.size() > budget.max_verify_bytes - hydrated_bytes) {
                    res.overall = VerificationResult::make_failure(VerificationFailureKind::VERIFY_MEMORY_LIMIT,
                                                                   "hydrated proof bytes exceed max_verify_bytes");
                    return res;
                }
                hydrated_bytes += pit->second.size();
            }
            used_proofs.insert(ref);
            hydrated.proofs.emplace(ref, pit->second);
        }

        const VerifyBudget sub_budget = make_sub_budget();
        nominal::BundleVerification bv = nominal::verify_bundle(hydrated, sub_budget, scope);
        if (bv.overall.status != VerificationStatus::VALID) {
            res.overall = bv.overall;
            return res;
        }
        total_verified_nodes += bv.overall.verified_nodes;
        total_verified_edges += bv.overall.verified_edges;
        if (auto lim = check_budget(bv.overall.verified_nodes)) {
            res.overall = *lim;
            return res;
        }

        auto map_key = std::make_pair(eb.root_sfen, eb.root_move);
        if (!verified_map.emplace(std::move(map_key), VerifiedEntry{std::move(hydrated), std::move(bv)}).second) {
            res.overall = VerificationResult::make_failure(VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
                                                           "duplicate evaluation for (root_sfen, root_move)");
            return res;
        }
        ++res.bundles_verified;
    }

    for (const auto& [h, _] : cert.proofs) {
        if (used_proofs.count(h) == 0) {
            res.overall = VerificationResult::make_failure(VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
                                                           "unreferenced proof in top-level proofs: " + h);
            return res;
        }
    }

    // 3. Re-run §2 solution-tree walk strictly against verified_map (Zero-Trust: no TT, no DfPnSolver).
    WalkRequest vreq;
    vreq.ruleset = cert.ruleset;
    vreq.root_sfen = cert.root_sfen;
    vreq.attacker = cert.attacker;
    vreq.main_pv = cert.main_pv;
    vreq.budget.verify = make_sub_budget();
    vreq.budget.external_stop = budget.external_stop;
    vreq.strict_history_parse = true;

    std::set<std::pair<std::string, std::optional<std::string>>> used_evals;

    vreq.oracle = [&verified_map, &used_evals](const std::string& sfen, const std::optional<std::string>& root_move) {
        auto it = verified_map.find({sfen, root_move});
        if (it != verified_map.end()) {
            used_evals.insert(it->first);
            return OracleAnswer{it->second.hydrated};
        }
        NominalBundle empty;
        empty.root_sfen = sfen;
        empty.root_move = root_move;
        empty.status = IntervalStatus::UNKNOWN;
        empty.reason = Reason::NONE;
        return OracleAnswer{std::move(empty)};
    };

    vreq.view_fn = [&verified_map](const nominal::NominalRequest& nreq, const NominalBundle& bundle) {
        auto it = verified_map.find({nreq.root_sfen, nreq.root_move});
        if (it == verified_map.end()) {
            nominal::VerifiedNominalView v;
            v.status = IntervalStatus::UNKNOWN;
            v.reason = Reason::NOMINAL_BUDGET_EXHAUSTED;
            v.can_export_bundle = false;
            return v;
        }
        return nominal::nominal_view_from_bundle(nreq, bundle, it->second.bv);
    };

    WalkResult derived_walk = walk(vreq);
    if (!derived_walk.error.empty() && !derived_walk.two_kings) {
        res.overall = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                       "completeness walk rejected input: " + derived_walk.error);
        return res;
    }
    if (used_evals.size() != verified_map.size()) {
        res.overall = VerificationResult::make_failure(VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
                                                       "unreferenced evaluation in evaluations");
        return res;
    }
    Verdict derived_verdict = judge(derived_walk.findings, derived_walk.unknown_branches,
                                    derived_walk.coverage_complete, cert.surplus_policy,
                                    derived_walk.two_kings, derived_walk.coverage);

    res.verdict = derived_verdict;
    res.coverage_complete = derived_walk.coverage_complete;
    res.two_kings = derived_walk.two_kings;
    res.findings = derived_walk.findings;
    res.unknown_branches = derived_walk.unknown_branches;

    if (auto lim = check_budget(derived_walk.coverage.attacker_nodes + derived_walk.coverage.defender_nodes)) {
        res.overall = *lim;
        return res;
    }

    // 4. Compare every claimed field against independent re-derivation (fail-closed on any mismatch).
    if (cert.two_kings != derived_walk.two_kings) {
        res.overall = VerificationResult::make_failure(VerificationFailureKind::STATE_MISMATCH,
                                                       "claimed two_kings disagrees with re-derived value");
        return res;
    }
    if (cert.coverage_complete != derived_walk.coverage_complete) {
        res.overall = VerificationResult::make_failure(VerificationFailureKind::STATE_MISMATCH,
                                                       "claimed coverage_complete disagrees with re-derived value");
        return res;
    }
    if (cert.verdict.status != derived_verdict.status ||
        cert.verdict.reason != derived_verdict.reason ||
        cert.verdict.defects != derived_verdict.defects ||
        cert.verdict.notes != derived_verdict.notes ||
        cert.verdict.unknown != derived_verdict.unknown ||
        cert.verdict.coverage.attacker_nodes != derived_verdict.coverage.attacker_nodes ||
        cert.verdict.coverage.defender_nodes != derived_verdict.coverage.defender_nodes) {
        res.overall = VerificationResult::make_failure(VerificationFailureKind::STATE_MISMATCH,
                                                       "claimed verdict/coverage disagrees with re-derived values");
        return res;
    }
    if (!findings_match(cert.findings, derived_walk.findings)) {
        res.overall = VerificationResult::make_failure(VerificationFailureKind::STATE_MISMATCH,
                                                       "claimed findings disagree with re-derived findings");
        return res;
    }
    if (!unknown_branches_match(cert.unknown_branches, derived_walk.unknown_branches)) {
        res.overall = VerificationResult::make_failure(VerificationFailureKind::STATE_MISMATCH,
                                                       "claimed unknown_branches disagree with re-derived branches");
        return res;
    }

    res.overall = VerificationResult::make_valid(total_verified_nodes, total_verified_edges);
    return res;
}

}  // namespace kagero::proof::completeness
