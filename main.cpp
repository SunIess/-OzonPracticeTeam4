#include "TrendAnalyzer.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <map>
#include <string>
#include <set>
#include <algorithm>
struct QueryStats {
    double average;
    int maximum;
    int minimum;
    double growth;
};
QueryStats calculateStats(const std::vector<int>& counts) {
    QueryStats stats;
    double sum = 0;
    stats.maximum = counts[0];
    stats.minimum = counts[0];
    for (int count : counts) {
        sum += count;
        stats.maximum = std::max(stats.maximum, count);
        stats.minimum = std::min(stats.minimum, count);
    }
    stats.average = sum / counts.size();
    if (counts.front() != 0) {
        stats.growth = (
            static_cast<double>(counts.back() - counts.front())
            / counts.front()
        ) * 100;
    } else {
        stats.growth = 0;
    }
    return stats;
}
std::vector<std::string> split(const std::string& line, char delimiter = ',') {
    std::vector<std::string> tokens;
    std::string token;
    std::istringstream tokenStream(line);
    while (std::getline(tokenStream, token, delimiter)) {
        tokens.push_back(token);
    }
    return tokens;
}
int main() {
    std::ifstream file("events.csv");
    if (!file.is_open()) {
        std::cout << "Ошибка: Не удалось открыть файл events.csv" << std::endl;
        return 1;
    }
    std::map<std::string, std::map<std::string, int>> raw_counts;
    std::set<std::string> unique_dates;
    std::string line;
    bool is_header = true;
    while (std::getline(file, line)) {
        if (is_header) {
            is_header = false;
            continue;
        }
        std::vector<std::string> cols = split(line, ',');
        if (cols.size() < 5) continue;
        std::string timestamp = cols[1];
        if (timestamp.size() < 10) continue;
        std::string date = timestamp.substr(0, 10);
        unique_dates.insert(date);
        std::string query = cols[4];
        if (cols[2] != "search" || query.empty()) continue;
        raw_counts[query][date]++;
    }
    file.close();
    std::vector<std::string> sorted_dates(
        unique_dates.begin(), unique_dates.end()
    );
    int window_size = 14;
    int total_days = sorted_dates.size();
    int start_day = std::max(0, total_days - window_size);
    std::vector<std::string> window_dates;
    for (int i = start_day; i < total_days; ++i) {
        window_dates.push_back(sorted_dates[i]);
    }
    std::map<std::string, std::vector<int>> daily_queries;
    for (const auto& pair : raw_counts) {
        std::string query = pair.first;
        std::vector<int> counts_per_day;
        for (const std::string& date : window_dates) {
            int count = 0;
            auto it = pair.second.find(date);
            if (it != pair.second.end()) {
                count = it->second;
            }
            counts_per_day.push_back(count);
        }
        daily_queries[query] = counts_per_day;
    }
    TrendAnalyzer analyzer;
    std::vector<TrendItem> top_trends = analyzer.analyze(daily_queries);
    std::cout << "=== ТОП-10 ТРЕНДОВЫХ ЗАПРОСОВ ==="
              << std::endl;
    if (top_trends.empty()) {
        std::cout << "Запросов с подтверждённым ростом не найдено.\n";
    }
    for (size_t i = 0; i < top_trends.size(); ++i) {
        std::cout << i + 1 << ". " << top_trends[i].query << "\n";
        std::cout << "   Скор: " << top_trends[i].score << "\n";
        std::cout << "   Дата начала роста: " << window_dates[top_trends[i].start_day] << "\n";
        std::cout << "   Причина: " << top_trends[i].explanation << "\n";
        const std::vector<int>& counts =
            daily_queries[top_trends[i].query];
        QueryStats stats = calculateStats(counts);
        std::cout << "   Среднее количество: " << stats.average << "\n";
        std::cout << "   Максимум за день: " << stats.maximum << "\n";
        std::cout << "   Минимум за день: " << stats.minimum << "\n";
        if (counts.front() != 0) {
            std::cout << "   Изменение за период: " << stats.growth << "%\n\n";
        } 
        else {
            std::cout << "   Изменение за период: с 0 до " << counts.back() << "\n\n";
        }
    }
    return 0;
}