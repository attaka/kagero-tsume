// Phase 2 trial implementation (DS-01): adversarial dataset driver.
// Reads a GMN-04 manifest (kagero.adversarial_manifest.v*), parses each case with
// the strict kagero.cert.v1 codec, applies any budget_override, runs the
// independent verifier and compares the result with the manifest expectations.
// Expectations are never modified; provisional/open cases are reported but not
// treated as PASS/FAIL gates for confirmed behaviour.
//
// Usage: adversarial_driver <manifest.json> [--verbose]
#include "cert_json.hpp"
#include "json.hpp"
#include "verifier.hpp"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace kagero::proof;

namespace {

bool read_file(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

std::string dirname_of(const std::string& path) {
    const std::size_t p = path.find_last_of('/');
    return p == std::string::npos ? std::string(".") : path.substr(0, p);
}

bool status_from(const std::string& s, VerificationStatus& out) {
    if (s == "VALID") { out = VerificationStatus::VALID; return true; }
    if (s == "INVALID") { out = VerificationStatus::INVALID; return true; }
    if (s == "UNKNOWN") { out = VerificationStatus::UNKNOWN; return true; }
    return false;
}

bool failure_from(const std::string& s, VerificationFailureKind& out) {
    // Parse by name via failure_kind_name over the enum range.
    for (int i = 0; i <= 21; ++i) {
        const VerificationFailureKind k = static_cast<VerificationFailureKind>(i);
        if (s == failure_kind_name(k)) {
            out = k;
            return true;
        }
    }
    return false;
}

void apply_budget_override(const json::Value& override_obj, VerifyBudget& b) {
    if (!override_obj.is(json::Value::Type::Object)) return;
    auto u64_of = [&](const char* key, uint64_t& out) {
        const json::Value* v = override_obj.find(key);
        uint64_t n = 0;
        if (v != nullptr && v->is(json::Value::Type::Number) && v->as_u64(n)) out = n;
    };
    auto bool_of = [&](const char* key, bool& out) {
        const json::Value* v = override_obj.find(key);
        if (v != nullptr && v->is(json::Value::Type::Bool)) out = v->boolean;
    };
    u64_of("max_verify_nodes", b.max_verify_nodes);
    u64_of("max_verify_bytes", b.max_verify_bytes);
    u64_of("max_verify_time_ms", b.max_verify_time_ms);
    bool_of("force_deadline_expired", b.force_deadline_expired);
    bool_of("external_stop", b.external_stop);
    bool_of("simulate_sat_bound_overflow", b.simulate_sat_bound_overflow);
}

struct Row {
    std::string case_id;
    std::string maturity;
    VerificationStatus got_status = VerificationStatus::INVALID;
    VerificationFailureKind got_kind = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
    uint32_t got_plies = 0;
    int got_exit = 1;
    VerificationStatus exp_status = VerificationStatus::INVALID;
    VerificationFailureKind exp_kind = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
    bool check_plies = false;
    uint32_t exp_plies = 0;
    int exp_exit = 1;
    bool status_ok = false;
    bool kind_ok = false;
    bool plies_ok = true;
    bool exit_ok = false;
    std::string detail;
};

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: adversarial_driver <manifest.json> [--verbose]\n";
        return 64;
    }
    const std::string manifest_path = argv[1];
    const bool verbose = (argc >= 3 && std::string(argv[2]) == "--verbose");

    std::string mtext;
    if (!read_file(manifest_path, mtext)) {
        std::cerr << "cannot read manifest: " << manifest_path << "\n";
        return 64;
    }
    json::Value mroot;
    json::ParseError perr;
    if (!json::parse(mtext, mroot, perr)) {
        std::cerr << "manifest JSON parse error at " << perr.offset << ": " << perr.message << "\n";
        return 64;
    }
    const json::Value* cases = mroot.find("cases");
    if (cases == nullptr || !cases->is(json::Value::Type::Array)) {
        std::cerr << "manifest has no cases array\n";
        return 64;
    }
    const std::string base_dir = dirname_of(manifest_path);
    std::string schema = "?";
    if (const json::Value* sv = mroot.find("schema_version"); sv && sv->is(json::Value::Type::String)) {
        schema = sv->text;
    }

    int confirmed_total = 0, confirmed_pass = 0;
    int provisional_total = 0, provisional_match = 0;
    int open_total = 0, open_match = 0;
    int other_total = 0, other_pass = 0;

    std::cout << "manifest: " << manifest_path << " (" << schema << ", " << cases->array.size()
              << " cases)\n";
    std::cout << "ID        | maturity    | expected                 | got                      | plies | result\n";
    std::cout << "----------+-------------+--------------------------+--------------------------+-------+-------\n";

    for (const json::Value& ce : cases->array) {
        Row row;
        auto str_field = [&](const char* key, std::string& out) -> bool {
            const json::Value* v = ce.find(key);
            if (v == nullptr || !v->is(json::Value::Type::String)) return false;
            out = v->text;
            return true;
        };
        std::string id, file, exp_status_s, exp_kind_s, maturity = "confirmed";
        if (!str_field("case_id", id) || !str_field("file", file)) {
            std::cerr << "manifest entry missing case_id/file\n";
            return 64;
        }
        row.case_id = id;
        str_field("spec_maturity", maturity);
        row.maturity = maturity;
        if (!str_field("expected_status", exp_status_s) ||
            !status_from(exp_status_s, row.exp_status) ||
            !str_field("expected_failure_kind", exp_kind_s) ||
            !failure_from(exp_kind_s, row.exp_kind)) {
            std::cerr << id << ": invalid expected_status/expected_failure_kind\n";
            return 64;
        }
        if (const json::Value* dp = ce.find("expected_derived_plies");
            dp != nullptr && dp->is(json::Value::Type::Number)) {
            uint64_t n = 0;
            if (dp->as_u64(n) && n <= 0xFFFFFFFFull) {
                row.check_plies = true;
                row.exp_plies = static_cast<uint32_t>(n);
            }
        }
        if (const json::Value* ex = ce.find("expected_cli_exit_code");
            ex != nullptr && ex->is(json::Value::Type::Number)) {
            uint64_t n = 0;
            if (ex->as_u64(n)) row.exp_exit = static_cast<int>(n);
        }

        std::string ctext;
        const std::string cpath = base_dir + "/" + file;
        if (!read_file(cpath, ctext)) {
            std::cerr << id << ": cannot read case file " << cpath << "\n";
            return 64;
        }
        const CertificateParseResult pr = parse_certificate_json(ctext);
        VerificationResult res;
        if (!pr.certificate.has_value()) {
            res = pr.error;
        } else {
            VerifyBudget b;
            if (const json::Value* bo = ce.find("budget_override"); bo != nullptr) {
                apply_budget_override(*bo, b);
            }
            res = verify_certificate(*pr.certificate, b);
        }
        row.got_status = res.status;
        row.got_kind = res.failure_kind;
        row.got_plies = res.derived_plies;
        row.got_exit = res.exit_code();
        row.detail = res.detail;

        row.status_ok = (row.got_status == row.exp_status);
        row.kind_ok = (row.got_kind == row.exp_kind);
        row.plies_ok = !row.check_plies || (row.got_plies == row.exp_plies);
        row.exit_ok = (row.got_exit == row.exp_exit);
        const bool match = row.status_ok && row.kind_ok && row.plies_ok && row.exit_ok;

        if (row.maturity == "confirmed") {
            ++confirmed_total;
            if (match) ++confirmed_pass;
        } else if (row.maturity == "provisional") {
            ++provisional_total;
            if (match) ++provisional_match;
        } else if (row.maturity == "open") {
            ++open_total;
            if (match) ++open_match;
        } else {
            ++other_total;
            if (match) ++other_pass;
        }

        std::string exp_col = exp_status_s + "/" + exp_kind_s;
        std::string got_col = std::string(status_name(row.got_status)) + "/" +
                              failure_kind_name(row.got_kind);
        std::cout << id;
        for (int i = static_cast<int>(id.size()); i < 9; ++i) std::cout << ' ';
        std::cout << " | " << row.maturity;
        for (int i = static_cast<int>(row.maturity.size()); i < 11; ++i) std::cout << ' ';
        std::cout << " | " << exp_col;
        for (int i = static_cast<int>(exp_col.size()); i < 24; ++i) std::cout << ' ';
        std::cout << " | " << got_col;
        for (int i = static_cast<int>(got_col.size()); i < 24; ++i) std::cout << ' ';
        std::cout << " | ";
        if (row.check_plies) {
            std::cout << row.got_plies << "/" << row.exp_plies;
        } else {
            std::cout << row.got_plies << "/n/a";
        }
        std::cout << " | ";
        if (row.maturity == "confirmed") {
            std::cout << (match ? "PASS" : "MISMATCH");
        } else {
            std::cout << (match ? "match" : "MISMATCH") << " (" << row.maturity << ", not arbitrated)";
        }
        if (!match || verbose) {
            if (!row.detail.empty()) std::cout << "  detail: " << row.detail;
            if (!row.plies_ok) std::cout << "  [derived_plies mismatch]";
            if (!row.kind_ok) std::cout << "  [failure_kind mismatch]";
            if (!row.status_ok) std::cout << "  [status mismatch]";
            if (!row.exit_ok) std::cout << "  [exit code mismatch: got " << row.got_exit << "]";
        }
        std::cout << "\n";
    }

    std::cout << "\nsummary: confirmed " << confirmed_pass << "/" << confirmed_total
              << " PASS; provisional " << provisional_match << "/" << provisional_total
              << " match (not a gate); open " << open_match << "/" << open_total
              << " match (not a gate)";
    if (other_total > 0) std::cout << "; other " << other_pass << "/" << other_total;
    std::cout << "\n";
    return (confirmed_pass == confirmed_total) ? 0 : 1;
}
