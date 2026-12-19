#include "proof/completeness_walk.hpp"

#include "proof/extractor_mate.hpp"
#include "proof/verifier.hpp"

#include <algorithm>
#include <optional>
#include <sstream>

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
        OracleAnswer a;
        a.bundle = nominal::NominalEvaluator::evaluate(req).bundle;
        a.verification = nominal::verify_bundle(a.bundle, budget.verify);
        return a;
    };
}

namespace {

bool is_sha256_hex(const std::string& h) {
    return h.size() == 64 && h.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
}

// (e): a well-formed SHA-256 reference present in the bundle's proofs.
bool has_proof(const NominalBundle& b, const std::optional<std::string>& h) {
    return h.has_value() && is_sha256_hex(*h) && b.proofs.count(*h) == 1;
}

// (a)-(d). nullopt when the answer may be used for (sfen, attacker, m).
std::optional<UnknownReason> rejection(const OracleAnswer& a, const std::string& sfen, Color attacker,
                                       const std::string& m) {
    const NominalBundle& b = a.bundle;
    if (b.root_sfen != sfen || b.attacker != attacker) return UnknownReason::verification_failed;  // (a)
    if (!b.root_move.has_value() || *b.root_move != m) return UnknownReason::verification_failed;  // (b)
    switch (a.verification.overall.status) {                                                       // (c)
        case VerificationStatus::VALID: break;
        case VerificationStatus::UNKNOWN: return UnknownReason::budget_exhausted;
        default: return UnknownReason::verification_failed;
    }
    const nominal::Interval& iv = b.nominal;                                                       // (d)
    if (iv.lb && iv.ub && *iv.lb > *iv.ub) return UnknownReason::verification_failed;
    if (nominal::classify_interval(iv) != b.status) return UnknownReason::verification_failed;
    if (a.verification.nominal != iv || a.verification.status != b.status) return UnknownReason::verification_failed;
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

bool board_has_two_kings(const std::string& sfen) {
    std::istringstream iss(sfen);
    std::string board;
    iss >> board;
    return board.find('K') != std::string::npos && board.find('k') != std::string::npos;
}

class Walker {
public:
    Walker(const WalkRequest& req, WalkResult& out) : req_(req), out_(out) {
        oracle_ = req.oracle ? req.oracle : make_nominal_oracle(req.ruleset, req.attacker, req.budget);
    }

    void run();

private:
    using Path = std::vector<std::string>;

    void reject_input(const std::string& error, Path path, UnknownReason reason = UnknownReason::proof_missing) {
        out_.error = error;
        out_.unknown_branches.push_back({std::move(path), reason});
    }
    void unknown(Path path, UnknownReason reason) { out_.unknown_branches.push_back({std::move(path), reason}); }

    std::optional<OracleAnswer> ask(const std::string& sfen, const std::string& m) {
        try {
            return oracle_(sfen, m);
        } catch (...) {
            return std::nullopt;
        }
    }

    // Replays main_pv; false (with the input rejected) on any inconsistency.
    bool replay(std::vector<ExactBoardKey>& before);
    void attacker_node(const ExactBoardKey& p, const Path& prefix, const std::string& sakui, bool final_node);

    const WalkRequest& req_;
    WalkResult& out_;
    Oracle oracle_;
};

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

void Walker::attacker_node(const ExactBoardKey& p, const Path& prefix, const std::string& sakui, bool final_node) {
    ++out_.coverage.attacker_nodes;
    const std::string sfen = MateDagExtractor::exact_key_to_sfen(p, 1);

    // V*: certified value of the 作意 move, with both bound proofs.
    auto star = ask(sfen, sakui);
    if (!star) {
        unknown(prefix, UnknownReason::proof_missing);
        return;
    }
    if (auto why = rejection(*star, sfen, req_.attacker, sakui)) {
        unknown(prefix, *why);
        return;
    }
    if (star->bundle.status != IntervalStatus::CERTIFIED) {
        unknown(prefix, unsettled_reason(star->bundle.status));
        return;
    }
    if (!has_proof(star->bundle, star->bundle.ub_proof) || !has_proof(star->bundle, star->bundle.lb_proof)) {
        unknown(prefix, UnknownReason::proof_missing);
        return;
    }
    const uint32_t vstar = *star->bundle.nominal.ub;

    for (const auto& c : rules::generate_legal_checks(p, req_.ruleset)) {
        const std::string m = rules::format_usi_move(c);
        if (m == sakui) continue;
        Path at = prefix;
        at.push_back(m);
        auto ans = ask(sfen, m);
        if (!ans) {
            unknown(at, UnknownReason::proof_missing);
            continue;
        }
        if (auto why = rejection(*ans, sfen, req_.attacker, m)) {
            unknown(at, *why);
            continue;
        }
        const NominalBundle& b = ans->bundle;
        const nominal::Interval& iv = b.nominal;
        auto defect = [&](FindingKind kind) {
            if (!has_proof(b, b.ub_proof)) {
                unknown(at, UnknownReason::proof_missing);
                return;
            }
            Finding f;
            f.path = prefix;
            f.move = m;
            f.kind = kind;
            f.cert_sha256 = *b.ub_proof;
            f.verified = true;  // (c) passed
            out_.evidence[*b.ub_proof] = b.proofs.at(*b.ub_proof);
            out_.findings.push_back(std::move(f));
        };
        if (iv.ub && *iv.ub < vstar) {
            defect(FindingKind::shorter_yozume);
        } else if (iv.lb && iv.ub && *iv.lb == vstar && *iv.ub == vstar) {
            if (!final_node) defect(FindingKind::same_length_yozume);
            else if (r0_equivalent(p, m, sakui, req_.attacker)) defect(FindingKind::promotion_equivalent);
            else defect(FindingKind::final_move_non_unique);
        } else if (iv.lb && *iv.lb > vstar) {
            if (!has_proof(b, b.lb_proof)) unknown(at, UnknownReason::proof_missing);
        } else {
            unknown(at, unsettled_reason(b.status));
        }
    }
}

void Walker::run() {
    out_.coverage_complete = false;
    if (board_has_two_kings(req_.root_sfen)) {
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
            attacker_node(before[i], prefix, pv[i], i + 1 == pv.size());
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
