#pragma once
#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <algorithm>
#include <sstream>
#include <iomanip>
struct TrendItem {
    std::string query;
    double score;
    std::string explanation;
    int start_day = -1;
};
class TrendAnalyzer {
private:
    double lambda = 0.231;
    int min_jump = 5;
    double jump_ratio = 1.5;
    int past_days = 3;
    int confirmation_days = 2;
    int find_start(const std::vector<int>& data, double& baseline) {
        int n = static_cast<int>(data.size());
        if (n < past_days + 1 + confirmation_days) return -1;
        int start = -1;
        int growing_days = 0;
        int min_after = data.back();
        for (int i = n - 2; i >= past_days; --i) {
            if (data[i + 1] > data[i]) {
                growing_days++;
            }
            min_after = std::min(min_after, data[i]);
            int days_after = n - 1 - i;
            if (days_after < confirmation_days) continue;
            double mean = 0;
            for (int j = i - past_days; j < i; ++j) {
                mean += data[j];
            }
            mean /= past_days;
            double reference = std::max(
                mean, static_cast<double>(data[i - 1])
            );
            if (data[i] < reference * jump_ratio ||
                data[i] - reference < min_jump) {
                continue;
            }
            if (3.0 * growing_days < 2.0 * days_after) continue;
            if (min_after < 0.8 * data[i]) continue;
            if (data.back() <= data[i] ||
                data.back() <= data[n - 3]) continue;

            start = i;
            baseline = mean;
        }
        return start;
    }
    double calculate_score(const std::vector<int>& data, int start, double baseline) {
        double score = 0;
        int n = static_cast<int>(data.size());
        for (int i = start; i < n; ++i) {
            int days_ago = n - 1 - i;
            double weight = std::exp(-lambda * days_ago);

            score += std::max(0.0, data[i] - baseline) * weight;
        }
        return score;
    }
    std::string generate_explanation(const std::vector<int>& data, int start, double baseline) {
        std::ostringstream exp;
        exp << std::fixed << std::setprecision(1);
        exp << "Скачок: " << baseline << " -> " << data[start]
            << " запросов. Сейчас: " << data.back() << ". ";
        if (baseline > 0) {
            exp << "Рост относительно спроса до скачка: +"
                << (data.back() / baseline - 1.0) * 100 << "%. ";
        } else {
            exp << "Спрос вырос с нуля. ";
        }

        exp << "После скачка рост продолжается "
            << data.size() - 1 - start << " дн.";
        return exp.str();
    }
public:
    std::vector<TrendItem> analyze(
        const std::map<std::string, std::vector<int>>& daily_queries) {
        std::vector<TrendItem> trends;
        for (const auto& pair : daily_queries) {
            const std::string& query = pair.first;
            const std::vector<int>& data = pair.second;
            if (query.empty() || data.empty()) continue;
            bool valid = true;
            for (int x : data) {
                if (x < 0) {
                    valid = false;
                    break;
                }
            }
            if (!valid) continue;
            double baseline = 0;
            int start = find_start(data, baseline);
            if (start == -1) continue;
            TrendItem item;
            item.query = query;
            item.score = calculate_score(data, start, baseline);
            item.explanation = generate_explanation(data, start, baseline);
            item.start_day = start;
            trends.push_back(item);
        }
        std::sort(trends.begin(), trends.end(),
            [](const TrendItem& a, const TrendItem& b) {
                if (a.score != b.score) return a.score > b.score;
                return a.query < b.query;
            });
        if (trends.size() > 10) {
            trends.resize(10);
        }
        return trends;
    }
};