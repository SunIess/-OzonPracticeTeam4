#pragma once

#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <algorithm>
#include <iostream>
#include <sstream>
#include <iomanip>

struct TrendItem {
    std::string query;
    double score = 0.0;
    std::string explanation;

    double growth = 0.0;
    double recent_volume = 0.0;
    double consistency = 0.0;
};

class TrendAnalyzer {
private:
    int min_volume;
    int min_days;

    double weight_growth;
    double weight_volume;
    double weight_consistency;
    double weight_momentum;

    static double clamp(double value, double min_value, double max_value) {
        return std::max(min_value, std::min(value, max_value));
    }

    double calculate_mean(const std::vector<int>& data, int begin, int end) const {
        if (begin >= end) return 0.0;

        double sum = 0.0;

        for (int i = begin; i < end; ++i) {
            sum += data[i];
        }

        return sum / (end - begin);
    }

    double calculate_stddev(const std::vector<int>& data, double mean, int begin, int end) const {
        if (end - begin < 2) return 0.0;

        double sum = 0.0;

        for (int i = begin; i < end; ++i) {
            double diff = data[i] - mean;
            sum += diff * diff;
        }

        return std::sqrt(sum / (end - begin - 1));
    }

    double calculate_growth(double previous, double current) const {
        const double smoothing = 2.0;

        return (current - previous) / (previous + smoothing);
    }

    double calculate_consistency(const std::vector<int>& data, int begin, int end, double previous_average) const {
        if (begin >= end) return 0.0;

        int positive_days = 0;

        for (int i = begin; i < end; ++i) {
            if (data[i] > previous_average) {
                positive_days++;
            }
        }

        return static_cast<double>(positive_days) / (end - begin);
    }

    double calculate_momentum(const std::vector<int>& data, int n) const {
        if (n < 21) return 0.5;

        double previous_week = calculate_mean(data, n - 14, n - 7);
        double current_week = calculate_mean(data, n - 7, n);
        double week_before = calculate_mean(data, n - 21, n - 14);

        double previous_growth = calculate_growth(week_before, previous_week);
        double current_growth = calculate_growth(previous_week, current_week);

        double acceleration = current_growth - previous_growth;

        return clamp(0.5 + acceleration / 2.0, 0.0, 1.0);
    }

    std::string generate_explanation(const TrendItem& item) const {
        std::ostringstream result;

        if (item.growth > 0.1) {
            result << "Спрос растет на "
                   << std::fixed << std::setprecision(1)
                   << item.growth * 100.0 << "%. ";
        }
        else if (item.growth < -0.1) {
            result << "Спрос снижается на "
                   << std::fixed << std::setprecision(1)
                   << std::abs(item.growth) * 100.0 << "%. ";
        }
        else {
            result << "Спрос остается стабильным. ";
        }

        if (item.consistency >= 0.7) {
            result << "Рост устойчивый. ";
        }
        else if (item.consistency >= 0.4) {
            result << "Рост нестабильный. ";
        }
        else {
            result << "Спрос колеблется. ";
        }

        result << "Среднее количество запросов за последние 7 дней: "
               << std::fixed << std::setprecision(1)
               << item.recent_volume << ".";

        return result.str();
    }

public:

    TrendAnalyzer() {
        min_volume = 5;
        min_days = 14;

        weight_growth = 0.50;
        weight_volume = 0.25;
        weight_consistency = 0.15;
        weight_momentum = 0.10;
    }

    std::vector<TrendItem> analyze(
        const std::map<std::string, std::vector<int>>& daily_queries,
        int top_count = 50
    ) const {

        std::vector<TrendItem> trends;

        for (const auto& pair : daily_queries) {
            const std::string& query = pair.first;
            const std::vector<int>& data = pair.second;

            if (query.empty() || static_cast<int>(data.size()) < min_days) {
                continue;
            }

            bool valid = true;
            int total_volume = 0;

            for (int value : data) {
                if (value < 0) {
                    valid = false;
                    break;
                }

                total_volume += value;
            }

            if (!valid || total_volume < min_volume) {
                continue;
            }

            int n = static_cast<int>(data.size());

            double previous_average = calculate_mean(data, n - 14, n - 7);
            double recent_average = calculate_mean(data, n - 7, n);

            double growth = calculate_growth(previous_average, recent_average);

            double consistency = calculate_consistency(
                data, n - 7, n, previous_average
            );

            double momentum = calculate_momentum(data, n);

            TrendItem item;

            item.query = query;
            item.growth = growth;
            item.recent_volume = recent_average;
            item.consistency = consistency;

            double growth_score = clamp(growth / 2.0, 0.0, 1.0);
            double volume_score = recent_average / (recent_average + 20.0);

            item.score =
                weight_growth * growth_score +
                weight_volume * volume_score +
                weight_consistency * consistency +
                weight_momentum * momentum;

            item.explanation = generate_explanation(item);

            trends.push_back(item);
        }

        std::sort(
            trends.begin(),
            trends.end(),
            [](const TrendItem& a, const TrendItem& b) {
                if (a.score != b.score) {
                    return a.score > b.score;
                }

                return a.growth > b.growth;
            }
        );

        if (top_count >= 0 && static_cast<int>(trends.size()) > top_count) {
            trends.resize(top_count);
        }

        return trends;
    }

    std::vector<TrendItem> selectTop10(
        const std::vector<TrendItem>& top50,
        int count = 10
    ) const {

        std::vector<TrendItem> result = top50;

        std::sort(
            result.begin(),
            result.end(),
            [](const TrendItem& a, const TrendItem& b) {
                return a.score > b.score;
            }
        );

        if (count >= 0 && static_cast<int>(result.size()) > count) {
            result.resize(count);
        }

        return result;
    }
};
