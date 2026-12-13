#pragma once
// ============================================================================
// МОДУЛЬ INDIVIDUAL: каркас роута.
// Не содержит математики — только вызовы функций варианта.
// ============================================================================

#include <string>
#include "../../lib/httplib.h"
#include "../../database.hpp"
#include "../../json.hpp"
#include "../../routes/auth.hpp"

// ────────────────────────────────────────────────────────────────────────────
// ПОДКЛЮЧИТЕ СВОЙ ВАРИАНТ ЗДЕСЬ (замените одну строку).
// ────────────────────────────────────────────────────────────────────────────
// #include "variant_roi.hpp"
#include "variant_mine.hpp"

namespace Individual {
    using namespace std;
    using namespace httplib;
    // Индивидуальные автотесты
    struct TestCase {
        string group;
        string name;
        bool ok;
    };

    inline vector<TestCase> run_variant_tests() {
        using namespace TaskVariant;

        auto approx_equal = [](double a, double b) {
            return std::abs(a - b) < 0.0001;
            };

        auto bad = [](const string& body) {
            return !validate(parse(body)).empty();
            };

        auto check = [](const string& body, auto condition) {
            auto in = parse(body);
            if (!validate(in).empty())
                return false;
            return condition(calculate(in));
            };

        const string control =
            R"({"scores":[45,78,92,35,67,80,55,90,62,76],"target_pass_rate":100})";

        return {
            // Корректные данные
            { "correct", "Basic statistics",
                check(control, [&](const Output& o) {
                    return o.count == 10 &&
                        approx_equal(o.mean, 68) &&
                        approx_equal(o.median, 71.5) &&
                        approx_equal(o.std_deviation, 18.8326);
                }) },

            { "correct", "Grade conversion",
                check(control, [](const Output& o) {
                    return o.grades ==
                        vector<int>{3,4,5,2,4,5,3,5,4,4};
                }) },

            { "correct", "Grade distribution",
                check(control, [](const Output& o) {
                    return o.grade_counts ==
                        std::array<int,4>{1,2,4,3}&&
                        o.grade_percents ==
                        std::array<double,4>{10,20,40,30};
                }) },

            { "correct", "Pass rate and quality rate",
                check(control, [&](const Output& o) {
                    return approx_equal(o.pass_rate, 90) &&
                        approx_equal(o.quality_rate, 70);
                }) },

            { "correct", "Required retakes",
                check(control, [](const Output& o) {
                    return o.required_passes == 1;
                }) },

            { "correct", "Rounding required retakes",
                check(R"({"scores":[20,35,40,65,85],"target_pass_rate":85})",
                    [](const Output& o) {
                        return o.required_passes == 2;
                    }) },

            { "correct", "JSON response",
                check(R"({"scores":[85]})",
                    [](const Output& o) {
                        string json = to_json(o);
                        return json.find("\"count\":1") != string::npos &&
                            json.find("\"mean\":85") != string::npos &&
                            json.find("\"grades\":[5]") != string::npos &&
                            json.find("\"distribution\":") != string::npos &&
                            json.find("\"required_passes\"") == string::npos;
                    }) },

            // Граничные значения
            { "boundary", "Grade scale boundaries",
                check(R"({"scores":[0,39.9,40,59.9,60,79.9,80,100]})",
                    [](const Output& o) {
                        return o.grades ==
                            vector<int>{2,2,3,3,4,4,5,5};
                    }) },

            { "boundary", "Single student",
                check(R"({"scores":[85]})",
                    [&](const Output& o) {
                        return approx_equal(o.mean, 85) &&
                            approx_equal(o.median, 85) &&
                            approx_equal(o.std_deviation, 0);
                    }) },

            { "boundary", "Equal scores",
                check(R"({"scores":[65,65,65,65]})",
                    [&](const Output& o) {
                        return approx_equal(o.mean, 65) &&
                            approx_equal(o.std_deviation, 0);
                    }) },

            { "boundary", "Zero target",
                check(R"({"scores":[10,20,30],"target_pass_rate":0})",
                    [](const Output& o) {
                        return o.target_pass_rate == 0 &&
                            o.required_passes == 0;
                    }) },

            { "boundary", "Target already achieved",
                check(R"({"scores":[85,90,95],"target_pass_rate":90})",
                    [](const Output& o) {
                        return o.required_passes == 0;
                    }) },

            // Некорректные данные
            { "invalid", "Negative score",
                bad(R"({"scores":[-5,60,80]})") },

            { "invalid", "Score above 100",
                bad(R"({"scores":[45,105,80]})") },

            { "invalid", "Negative target",
                bad(R"({"scores":[45,60,80],"target_pass_rate":-10})") },

            { "invalid", "Target above 100",
                bad(R"({"scores":[45,60,80],"target_pass_rate":110})") },

            { "invalid", "String instead of number",
                bad(R"({"scores":[45,"abc",80]})") },

            // Неполные данные
            { "incomplete", "Empty scores",
                bad(R"({"scores":[]})") },

            { "incomplete", "Missing scores",
                bad(R"({})") },

            // Ошибки структуры JSON
            { "invalid_json", "Duplicate scores",
                bad(R"({"scores":[45,60],"scores":[80]})") }
        };
    }
    inline void init_routes(Server& svr) {

        // ─── POST /works/calc-individual ────────────────────────────────────
        svr.Post("/api/v1.1/works/calc-individual", [](const Request& req, Response& res) {
            string role, name;
            int uid = Auth::auth(req, role, name);
            if (!uid) { res.status = 401; return; }

            auto in = TaskVariant::parse(req.body);

            string err = TaskVariant::validate(in);
            if (!err.empty()) {
                // [FIX] Записываем ошибку валидации в журнал.
                write_log("VALIDATION", "calc-individual: " + err);
                JObj o; o.str("error", err);
                res.status = 400;
                res.set_content(o.str(), "application/json");
                return;
            }

            auto out = TaskVariant::calculate(in);
            string result = TaskVariant::to_json(out);

            db_run("INSERT INTO works (user_id,datetime,input_json,result_json) "
                   "VALUES (?,?,?,?);",
                   {to_string(uid), now_iso(), req.body, result});
            res.set_content(result, "application/json");
        });

        // ─── GET /works/history-individual ──────────────────────────────────
        svr.Get("/api/v1.1/works/history-individual", [](const Request& req, Response& res) {
            string role, name;
            int uid = Auth::auth(req, role, name);
            if (!uid) { res.status = 401; return; }

            int limit = MAX_HISTORY_LIMIT;
            if (req.has_param("limit")) {
                try { limit = min(stoi(req.get_param_value("limit")), limit); }
                catch (...) {}
            }

            JArr arr;
            // [FIX] Отбираем только результаты нашего модуля.
            for (auto& r : db_all(
                "SELECT id,datetime,input_json,result_json FROM works "
                "WHERE user_id=? AND result_json LIKE ? "
                "ORDER BY id DESC LIMIT ?;",
                { to_string(uid), "%\"distribution\":%", to_string(limit) })) {
                JObj o;
                o.int_("id", stoll(r[0]));
                o.str("datetime", r[1]);
                o.raw("input", r[2]);
                o.raw("result", r[3]);
                arr.add(o.str());
            }
            res.set_content(arr.str(), "application/json");
        });
        // Индивидуальные автотесты
        svr.Get("/api/v1.1/admin/run-tests-individual",
            [](const Request& req, Response& res) {

                string role, name;

                if (!Auth::auth(req, role, name)) {
                    res.status = 401;
                    return;
                }

                if (!Auth::admin(role)) {
                    res.status = 403;
                    return;
                }

                auto tests = run_variant_tests();
                int passed = 0;
                JArr cases;

                for (size_t i = 0; i < tests.size(); ++i) {
                    if (tests[i].ok)
                        passed++;

                    JObj o;
                    o.int_("tc_id", static_cast<int>(i + 1));
                    o.str("group", tests[i].group);
                    o.str("name", tests[i].name);
                    o.str("status",
                        tests[i].ok ? "PASSED" : "FAILED");

                    cases.add(o.str());
                }

                int total = static_cast<int>(tests.size());

                JObj report;
                report.str("module", "Educational Results Analysis");
                report.str("status",
                    passed == total ? "success" : "failed");
                report.int_("total_tests", total);
                report.int_("passed", passed);
                report.int_("failed", total - passed);
                report.raw("test_cases", cases.str());

                res.set_content(report.str(), "application/json");
            });
    }
}