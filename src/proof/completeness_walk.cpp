#include "proof/completeness_walk.hpp"

#include "proof/extractor_mate.hpp"
#include "proof/verifier.hpp"

#include <algorithm>
#include <optional>

namespace kagero::proof::completeness {

using nominal::IntervalStatus;
using nominal::NominalBundle;

Oracle make_nominal_oracle(const Ruleset& ruleset, Color attacker, const nominal::NominalBudget& budget) {
    return [ruleset, attacker, budget](const std::string& sfen, const std::string& root_move) {
        nominal::NominalRequest req;
        req.ruleset = ruleset;
        req.root_sfen = sfen;
        req.attacker = attacker;
        req.root_move = root_move;
        req.budget = budget;
        return OracleAnswer{nominal::NominalEvaluator::evaluate(req).bundle};
    };
}

nominal::VerifiedNominalView verified_view(const nominal::NominalRequest& req, const NominalBundle& bundle) {
    return nominal::nominal_view_from_bundle(req, bundle, nominal::verify_bundle(bundle, req.budget.verify));
}

namespace {

bool is_sha256_hex(const std::string& h) {
    return h.size() == 64 && h.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
}

// (e): a well-formed SHA-256 reference present in the bundle's proofs.
bool has_proof(const NominalBundle& b, const std::optional<std::string>& h) {
    return h.has_value() && is_sha256_hex(*h) && b.proofs.count(*h) == 1;
}

bool has_both_proofs(const NominalBundle& b) { return has_proof(b, b.ub_proof) && has_proof(b, b.lb_proof); }

// (a)-(d) on the independently verified view. nullopt when the view may be used for the bundle.
std::optional<UnknownReason> rejection(const nominal::VerifiedNominalView& v, const NominalBundle& b) {
    if (!v.can_export_bundle) {                                                                    // (a)-(c)
        switch (v.reason) {
            case nominal::Reason::NODE_LIMIT:
            case nominal::Reason::TIME_LIMIT:
            case nominal::Reason::EXTERNAL_STOP:
            case nominal::Reason::NOMINAL_BUDGET_EXHAUSTED: return UnknownReason::budget_exhausted;
            default: return UnknownReason::verification_failed;
        }
    }
    const nominal::Interval& iv = v.nominal;                                                       // (d)
    if (iv.lb && iv.ub && *iv.lb > *iv.ub) return UnknownReason::verification_failed;
    if (nominal::classify_interval(iv) != v.status) return UnknownReason::verification_failed;
    if (b.nominal != iv || b.status != v.status) return UnknownReason::verification_failed;
    return std::nullopt;
}

UnknownReason unsettled_reason(IntervalStatus s) {
    return s == IntervalStatus::GAP ? UnknownReason::nominal_gap : UnknownReason::budget_exhausted;
}

// R0 (PHASE3_SPEC.md §1): same from, to and attacker hand; only the promotion flag differs.
bool r0_equivalent(const ExactBoardKey& p, const std::string& m, const std::string& sakui, Color attacker) {
    auto a = rules::parse_usi_move(m);
    auto b = rules::parse_usi_move(sakui);
    if (!a || !b || a->is_drop || b->is_drop) return false;
    if (a->from_sq != b->from_sq || a->to_sq != b->to_sq || a->promote == b->promote) return false;
    const ExactBoardKey ka = rules::apply_move(p, *a);
    const ExactBoardKey kb = rules::apply_move(p, *b);
    return attacker == Color::BLACK ? ka.black_hand == kb.black_hand : ka.white_hand == kb.white_hand;
}

// D5: a well-formed position with one black and one white king (it parses under dual_king).
bool is_two_king_position(const std::string& sfen, Ruleset ruleset, Color attacker) {
    ruleset.king_mode = KingMode::DUAL_KING;
    return parse_sfen_checked(sfen, ruleset, attacker, ProfileScope::KAGERO_INTERNAL, attacker).status.status ==
           VerificationStatus::VALID;
}

class Walker {
public:
    Walker(const WalkRequest& req, WalkResult& out) : req_(req), out_(out) {
        oracle_ = req.oracle ? req.oracle : make_nominal_oracle(req.ruleset, req.attacker, req.budget);
        view_fn_ = req.view_fn ? req.view_fn : ViewFn(verified_view);
    }

    void run();

private:
    using Path = std::vector<std::string>;

    // An oracle answer for (p, m) that passed (a)-(d); only `view`'s interval and status are used.
    struct Accepted {
        NominalBundle bundle;
        nominal::VerifiedNominalView view;
    };

    void reject_input(const std::string& error, Path path, UnknownReason reason = UnknownReason::proof_missing) {
        out_.error = error;
        out_.unknown_branches.push_back({std::move(path), reason});
    }
    void unknown(Path path, UnknownReason reason) { out_.unknown_branches.push_back({std::move(path), reason}); }

    // The accepted answer, or nullopt with the unverified branch `at` recorded.
    std::optional<Accepted> ask(const std::string& sfen, const std::string& m, const Path& at);

    // Replays main_pv; false (with the input rejected) on any inconsistency.
    bool replay(std::vector<ExactBoardKey>& before);
    void attacker_node(const ExactBoardKey& p, const Path& prefix, const std::string& sakui, uint32_t rem,
                       bool last_sakui_move);

    const WalkRequest& req_;
    WalkResult& out_;
    Oracle oracle_;
    ViewFn view_fn_;
};

std::optional<Walker::Accepted> Walker::ask(const std::string& sfen, const std::string& m, const Path& at) {
    Accepted a;
    try {
        a.bundle = oracle_(sfen, m).bundle;
    } catch (...) {
        unknown(at, UnknownReason::proof_missing);
        return std::nullopt;
    }
    nominal::NominalRequest nreq;
    nreq.ruleset = req_.ruleset;
    nreq.root_sfen = sfen;
    nreq.attacker = req_.attacker;
    nreq.root_move = m;
    nreq.budget = req_.budget;
    try {
        a.view = view_fn_(nreq, a.bundle);
    } catch (...) {
        unknown(at, UnknownReason::verification_failed);
        return std::nullopt;
    }
    if (auto why = rejection(a.view, a.bundle)) {
        unknown(at, *why);
        return std::nullopt;
    }
    return a;
}

bool Walker::replay(std::vector<ExactBoardKey>& before) {
    auto pr = parse_sfen_checked(req_.root_sfen, req_.ruleset, req_.attacker, ProfileScope::KAGERO_INTERNAL,
                                 req_.attacker);
    if (pr.status.status != VerificationStatus::VALID) {
        reject_input("root_sfen rejected: " + pr.status.message, {});
        return false;
    }
    const auto& pv = req_.main_pv;
    if (pv.empty() || pv.size() % 2 == 0) {
        reject_input("main_pv must have odd length", {});
        return false;
    }
    ExactBoardKey k = pr.key;
    for (size_t i = 0; i < pv.size(); ++i) {
        const Path prefix(pv.begin(), pv.begin() + static_cast<std::ptrdiff_t>(i));
        auto mv = rules::parse_usi_move(pv[i]);
        const auto legal = (i % 2 == 0) ? rules::generate_legal_checks(k, req_.ruleset)
                                        : rules::generate_legal_evasions(k, req_.ruleset);
        if (!mv || std::find(legal.begin(), legal.end(), *mv) == legal.end()) {
            reject_input("main_pv move " + std::to_string(i + 1) + " (" + pv[i] + ") is not a legal " +
                             (i % 2 == 0 ? "check" : "evasion"),
                         prefix);
            return false;
        }
        before.push_back(k);
        k = rules::apply_move(k, *mv);
    }
    if (!rules::generate_legal_evasions(k, req_.ruleset).empty()) {
        reject_input("main_pv does not end in mate", pv);
        return false;
    }
    return true;
}

void Walker::attacker_node(const ExactBoardKey& p, const Path& prefix, const std::string& sakui, uint32_t rem,
                           bool last_sakui_move) {
    const std::string sfen = MateDagExtractor::exact_key_to_sfen(p, 1);

    // V*: certified value of the 作意 move, with both bound proofs, equal to the plies left.
    auto star = ask(sfen, sakui, prefix);
    if (!star) return;
    if (star->view.status != IntervalStatus::CERTIFIED) {
        unknown(prefix, unsettled_reason(star->view.status));
        return;
    }
    if (!has_both_proofs(star->bundle)) {
        unknown(prefix, UnknownReason::proof_missing);
        return;
    }
    const uint32_t vstar = *star->view.nominal.ub;
    if (vstar != rem) {
        // The 作意 may contain mudaai (or disagrees with the oracle): nothing is judged against V*.
        unknown(prefix, UnknownReason::nominal_gap);
        return;
    }
    const bool final_node = last_sakui_move && vstar == 1;
    ++out_.coverage.attacker_nodes;

    for (const auto& c : rules::generate_legal_checks(p, req_.ruleset)) {
        const std::string m = rules::format_usi_move(c);
        if (m == sakui) continue;
        Path at = prefix;
        at.push_back(m);
        auto ans = ask(sfen, m, at);
        if (!ans) continue;
        const NominalBundle& b = ans->bundle;
        const nominal::Interval& iv = ans->view.nominal;
        auto defect = [&](FindingKind kind, bool needs_lb) {
            if (!has_proof(b, b.ub_proof) || (needs_lb && !has_proof(b, b.lb_proof))) {
                unknown(at, UnknownReason::proof_missing);
                return;
            }
            Finding f;
            f.path = prefix;
            f.move = m;
            f.kind = kind;
            f.cert_sha256 = *b.ub_proof;
            f.verified = true;  // (a)-(c) passed
            out_.evidence[*b.ub_proof] = b.proofs.at(*b.ub_proof);
            out_.findings.push_back(std::move(f));
            out_.finding_bundles.push_back(nominal::bundle_to_json(b));
        };
        if (iv.ub && *iv.ub < vstar) {
            defect(FindingKind::shorter_yozume, false);
        } else if (iv.lb && iv.ub && *iv.lb == vstar && *iv.ub == vstar) {
            if (!last_sakui_move) defect(FindingKind::same_length_yozume, true);
            else if (!final_node) unknown(at, UnknownReason::nominal_gap);  // unreachable while vstar == rem
            else if (r0_equivalent(p, m, sakui, req_.attacker)) defect(FindingKind::promotion_equivalent, true);
            else defect(FindingKind::final_move_non_unique, true);
        } else if (iv.lb && *iv.lb > vstar) {
            if (!has_proof(b, b.lb_proof)) unknown(at, UnknownReason::proof_missing);
        } else {
            unknown(at, unsettled_reason(ans->view.status));
        }
    }
}

void Walker::run() {
    out_.coverage_complete = false;
    if (is_two_king_position(req_.root_sfen, req_.ruleset, req_.attacker)) {
        out_.two_kings = true;
        reject_input("two kings (D5)", {}, UnknownReason::unsupported_ruleset);
        return;
    }
    if (req_.ruleset.king_mode != KingMode::SINGLE_KING) {
        reject_input("only single_king is supported", {}, UnknownReason::unsupported_ruleset);
        return;
    }
    std::vector<ExactBoardKey> before;
    if (!replay(before)) return;

    const auto& pv = req_.main_pv;
    for (size_t i = 0; i < pv.size(); ++i) {
        const Path prefix(pv.begin(), pv.begin() + static_cast<std::ptrdiff_t>(i));
        if (i % 2 == 0) {
            attacker_node(before[i], prefix, pv[i], static_cast<uint32_t>(pv.size() - i), i + 1 == pv.size());
        } else {
            // 4-2b-2a: the defender's other replies are not examined.
            ++out_.coverage.defender_nodes;
            unknown(prefix, UnknownReason::proof_missing);
        }
    }
}

}  // namespace

WalkResult walk(const WalkRequest& req) {
    WalkResult out;
    Walker(req, out).run();
    return out;
}

Verdict walk_and_judge(const WalkRequest& req, SurplusPolicy policy) {
    const WalkResult r = walk(req);
    return judge(r.findings, r.unknown_branches, r.coverage_complete, policy, r.two_kings, r.coverage);
}

}  // namespace kagero::proof::completeness
