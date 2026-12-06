#pragma once

// ============================================================================
// Индивидуальный вариант:
// Система статистического анализа образовательных результатов.
//
// Исполнитель: Рева Дарья Михайловна
// Группа: УИБО-01-25
// ============================================================================

#include <string>
#include <vector>
#include <algorithm>
#include <numeric>
#include <cmath>
#include <optional>
#include <array>
#include "../../json.hpp"
#include <regex>
#include <sstream>
#include <locale>

namespace TaskVariant {

    // Константы задачи
    constexpr double MIN_SCORE = 0.0;
    constexpr double MAX_SCORE = 100.0;
    constexpr double PASS_SCORE = 40.0;
    constexpr double GOOD_SCORE = 60.0;
    constexpr double EXCELLENT_SCORE = 80.0;

    // Структура входных данных
    struct Input {
        std::vector<double> scores;
        std::optional<double> target_pass_rate;
        std::string parse_error;
    };
    // Структура выходных данных
    struct Output {
        int count = 0;
        double mean = 0.0;
        double median = 0.0;
        double std_deviation = 0.0;
        double pass_rate = 0.0;
        double quality_rate = 0.0;

        std::vector<int> grades;
        std::array<int, 4> grade_counts{};
        std::array<double, 4> grade_percents{};

        std::optional<double> target_pass_rate;
        std::optional<int> required_passes;
    };
    // Проверка входных данных
    inline std::string validate(const Input& in) {

        if (!in.parse_error.empty())
            return in.parse_error;

        if (in.scores.empty())
            return "scores must not be empty";

        for (double score : in.scores) {
            if (!std::isfinite(score))
                return "scores must contain finite numbers";

            if (score < MIN_SCORE || score > MAX_SCORE)
                return "scores must be in [0, 100]";
        }

        if (in.target_pass_rate.has_value()) {
            double target = in.target_pass_rate.value();

            if (!std::isfinite(target) ||
                target < 0.0 || target > 100.0)
                return "target_pass_rate must be in [0, 100]";
        }

        return "";
    }
    // Расчёт среднего балла
    inline double calculateMean(const std::vector<double>& scores) {
        double sum = std::accumulate(scores.begin(), scores.end(), 0.0);
        return sum / scores.size();
    }
    // Расчёт медианы
    inline double calculateMedian(const std::vector<double>& scores) {
        std::vector<double> sorted = scores;
        std::sort(sorted.begin(), sorted.end());

        size_t n = sorted.size();

        if (n % 2 == 0)
            return (sorted[n / 2 - 1] + sorted[n / 2]) / 2.0;

        return sorted[n / 2];
    }
    // Расчёт стандартного отклонения
    inline double calculateStdDeviation(
        const std::vector<double>& scores, double mean) {

        size_t n = scores.size();

        if (n <= 1)
            return 0.0;

        double sq = 0.0;

        for (double score : scores) {
            double diff = score - mean;
            sq += diff * diff;
        }

        double variance = sq / (n - 1);

        return std::sqrt(variance);
    }
    // Перевод балла в пятибалльную оценку
    inline int convertToGrade(double score) {
        if (score < PASS_SCORE)
            return 2;

        if (score < GOOD_SCORE)
            return 3;

        if (score < EXCELLENT_SCORE)
            return 4;

        return 5;
    }
    // Расчёт распределения оценок
    inline std::array<int, 4> calculateDistribution(
        const std::vector<int>& grades) {

        std::array<int, 4> counts{};

        for (int grade : grades) {
            counts[grade - 2]++;
        }

        return counts;
    }
    // Расчёт процента успеваемости
    inline double calculatePassRate(
        const std::array<int, 4>& counts, int n) {

        int passed = counts[1] + counts[2] + counts[3];

        return passed * 100.0 / n;
    }
    // Расчёт качества знаний
    inline double calculateQualityRate(
        const std::array<int, 4>& counts, int n) {

        int quality = counts[2] + counts[3];

        return quality * 100.0 / n;
    }
    // Обратный расчёт успеваемости
    inline int calculateRequiredPasses(
        int n, int passed, double target) {

        int required = static_cast<int>(
            std::ceil(target * n / 100.0));

        return std::max(0, required - passed);
    }
    // Основная функция расчёта
    inline Output calculate(const Input& in) {
        Output out{};

        // Количество студентов
        out.count = static_cast<int>(in.scores.size());

        // Расчёт статистических показателей
        out.mean = calculateMean(in.scores);
        out.median = calculateMedian(in.scores);
        out.std_deviation =
            calculateStdDeviation(in.scores, out.mean);

        // Перевод баллов в оценки
        for (double score : in.scores) {
            out.grades.push_back(convertToGrade(score));
        }

        // Распределение оценок по количеству
        out.grade_counts = calculateDistribution(out.grades);

        // Распределение оценок по процентам
        for (int i = 0; i < 4; i++) {
            out.grade_percents[i] =
                out.grade_counts[i] * 100.0 / out.count;
        }

        // Процент успеваемости
        out.pass_rate =
            calculatePassRate(out.grade_counts, out.count);

        // Качество знаний
        out.quality_rate =
            calculateQualityRate(out.grade_counts, out.count);

        // Обратный расчёт при наличии целевого процента
        if (in.target_pass_rate.has_value()) {

            out.target_pass_rate = in.target_pass_rate;

            int passed = out.count - out.grade_counts[0];

            out.required_passes = calculateRequiredPasses(
                out.count,
                passed,
                in.target_pass_rate.value());
        }

        return out;
    }
    // Разбор входных данных JSON
    inline Input parse(const std::string& body) {
        Input in{};
        std::size_t pos = 0;
        bool scores_found = false;

        // Пропуск пробельных символов
        auto skip = [&]() {
            while (pos < body.size() &&
                (body[pos] == ' ' || body[pos] == '\n' ||
                    body[pos] == '\r' || body[pos] == '\t')) {
                pos++;
            }
            };

        // Проверка и чтение символа
        auto take = [&](char ch) -> bool {
            skip();

            if (pos < body.size() && body[pos] == ch) {
                pos++;
                return true;
            }

            return false;
            };

        // Формирование ошибки
        auto fail = [&](const std::string& message) -> Input {
            in.parse_error = message;
            return in;
            };

        // Чтение числового значения
        auto readNumber = [&](double& value) -> bool {
            skip();

            std::size_t start = pos;

            while (pos < body.size() &&
                body[pos] != ',' && body[pos] != ']' &&
                body[pos] != '}' && body[pos] != ' ' &&
                body[pos] != '\n' && body[pos] != '\r' &&
                body[pos] != '\t') {
                pos++;
            }

            std::string token = body.substr(start, pos - start);

            static const std::regex number_pattern(
                R"(-?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?)");

            if (!std::regex_match(token, number_pattern))
                return false;

            std::istringstream stream(token);
            stream.imbue(std::locale::classic());

            return static_cast<bool>(stream >> value) &&
                std::isfinite(value);
            };

        // Проверка начала JSON-объекта
        if (!take('{'))
            return fail("Expected JSON object");

        if (!take('}')) {
            while (true) {

                // Чтение имени параметра
                if (!take('"'))
                    return fail("Expected JSON key");

                std::size_t end = body.find('"', pos);

                if (end == std::string::npos)
                    return fail("Invalid JSON key");

                std::string key = body.substr(pos, end - pos);
                pos = end + 1;

                if (!take(':'))
                    return fail("Expected colon");

                // Чтение массива баллов
                if (key == "scores") {

                    if (scores_found)
                        return fail("Duplicate scores field");

                    scores_found = true;

                    if (!take('['))
                        return fail("scores must be an array");

                    if (!take(']')) {
                        while (true) {
                            double score = 0.0;

                            if (!readNumber(score))
                                return fail("Invalid score");

                            in.scores.push_back(score);

                            if (take(']'))
                                break;

                            if (!take(','))
                                return fail("Invalid scores array");
                        }
                    }
                }

                // Чтение целевой успеваемости
                else if (key == "target_pass_rate") {

                    if (in.target_pass_rate.has_value())
                        return fail("Duplicate target_pass_rate");

                    double target = 0.0;

                    if (!readNumber(target))
                        return fail("Invalid target_pass_rate");

                    in.target_pass_rate = target;
                }

                else {
                    return fail("Unknown JSON field");
                }

                if (take('}'))
                    break;

                if (!take(','))
                    return fail("Invalid JSON object");
            }
        }

        skip();

        if (pos != body.size())
            return fail("Unexpected characters after JSON");

        if (!scores_found)
            return fail("Missing scores field");

        return in;
    }
    // Формирование JSON-ответа
    inline std::string to_json(const Output& out) {
        JObj o;

        // Основные статистические показатели
        o.int_("count", out.count);
        o.num("mean", out.mean);
        o.num("median", out.median);
        o.num("std_deviation", out.std_deviation);
        o.num("pass_rate", out.pass_rate);
        o.num("quality_rate", out.quality_rate);

        // Массив пятибалльных оценок
        JArr grades;

        for (int grade : out.grades) {
            grades.add(std::to_string(grade));
        }

        o.raw("grades", grades.str());

        // Распределение оценок
        JObj distribution;

        for (int i = 0; i < 4; i++) {
            JObj item;

            item.int_("count", out.grade_counts[i]);
            item.num("percent", out.grade_percents[i]);

            distribution.raw(
                std::to_string(i + 2), item.str());
        }

        o.raw("distribution", distribution.str());

        // Результаты обратного расчёта
        if (out.target_pass_rate.has_value()) {
            o.num("target_pass_rate",
                out.target_pass_rate.value());
        }

        if (out.required_passes.has_value()) {
            o.int_("required_passes",
                out.required_passes.value());
        }

        return o.str();
    }
} // namespace TaskVariant