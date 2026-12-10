#pragma once

#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <algorithm>
#include <iostream>

struct TrendItem {
    std::string query;
    double score;
    std::string explanation; 
};

class TrendAnalyzer {
private:
    double lambda;
    int min_volume;
    int base_volume;
    double max_cv;

public:
    TrendAnalyzer() {
        lambda = 0.231;
        min_volume = 5;
        base_volume = 50;
        max_cv = 0.2;
    }

    std::vector<TrendItem> analyze(const std::map<std::string, std::vector<int>>& daily_queries) {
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

            double mean = calculate_mean(data);
            double stddev = calculate_stddev(data, mean);
            double cv = 0.0;

            if (mean > 0) {
                cv = stddev / mean;
            }
            if (cv < max_cv && mean > base_volume) {
                continue; 
            }

            if (mean < min_volume) {
                continue;
            }

            double score = calculate_score(data);

            std::string explanation = generate_explanation(data, cv);

            TrendItem item;
            item.query = query;
            item.score = score;
            item.explanation = explanation;
            trends.push_back(item);
        }

        std::sort(trends.begin(), trends.end(), [](const TrendItem& a, const TrendItem& b) {
            return a.score > b.score;
        });
        if (trends.size() > 10) {
            trends.resize(10);
        }

        return trends;
    }

private:

    double calculate_mean(const std::vector<int>& data) {
        double sum = 0;
        for(unsigned long i = 0; i < data.size(); ++i){
            sum += data[i];
        }
        return sum / data.size();
    }

    double calculate_stddev(const std::vector<int>& data, double mean) {
        if (data.size() < 2) return 0.0;
        double sum = 0;
        for(unsigned long i = 0; i < data.size(); ++i) {
            sum += (data[i] - mean) * (data[i] - mean);
        }
        return std::sqrt(sum / (data.size() - 1));
    }

    double calculate_score(const std::vector<int>& data) {
        double score = 0.0;
        int n = data.size();
        for (int i = 0; i < n; ++i) {
            int days_ago = n - 1 - i; 
            double weight = std::exp(-lambda * days_ago); 
            score += data[i] * weight;
        }
        return score;
    }
    
    std::string generate_explanation(const std::vector<int>& data, double cv) {
        std::string exp = "";
        int n = data.size();
        if (n >= 7) {
            int recent = data[n-1] + data[n-2] + data[n-3];
            int past = data[n-4] + data[n-5] + data[n-6] + data[n-7];
            if (past > 0) {
                double current_avg = recent / 3.0;
                double past_avg = past / 4.0;
                double growth = (current_avg / past_avg) - 1.0;
                
                if (growth > 0.1) {
                    int percent = growth * 100;
                    exp += "Рост за 3 дня: +" + std::to_string(percent) + "%. ";
                }
            }
        }
        if (cv > 0.5) {
            exp += " (всплеск). ";
        }

        if (exp == "") {
            exp = "Устойчивый рост интереса.";
        }

        return exp;
    }
};