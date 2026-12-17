
#include "TrendAnalyzer.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <map>
#include <string>
#include <set>
#include <algorithm>
#include <iomanip>

struct QueryStats {
    double average = 0.0;
    int maximum = 0;
    int minimum = 0;
    double growth = 0.0;
};

QueryStats calculateStats(const std::vector<int>& counts) {
    QueryStats stats;

    if (counts.empty()) {
        return stats;
    }

    int sum = 0;
    stats.maximum = counts[0];
    stats.minimum = counts[0];

    for (int count : counts) {
        sum += count;
        stats.maximum = std::max(stats.maximum, count);
        stats.minimum = std::min(stats.minimum, count);
    }

    stats.average = static_cast<double>(sum) / counts.size();

    if (counts.front() > 0) {
        stats.growth =
            (static_cast<double>(counts.back() - counts.front()) /
             counts.front()) * 100.0;
    }
    else if (counts.back() > 0) {
        stats.growth = 100.0;
    }

    return stats;
}

std::vector<std::string> split(
    const std::string& line,
    char delimiter = ','
) {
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
        std::cout << "Ошибка: Не удалось открыть файл events.csv"
                  << std::endl;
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

        if (cols.size() < 5) {
            continue;
        }

        std::string timestamp = cols[1];
        std::string query = cols[4];

        if (query.empty() || timestamp.size() < 10) {
            continue;
        }

        std::string date = timestamp.substr(0, 10);

        unique_dates.insert(date);
        raw_counts[query][date]++;
    }

    file.close();

    if (unique_dates.size() < 14) {
        std::cout << "Недостаточно данных. Необходимо минимум 14 дней."
                  << std::endl;
        return 1;
    }

    std::vector<std::string> sorted_dates(
        unique_dates.begin(),
        unique_dates.end()
    );

    const int window_size = 14;

    int total_days = static_cast<int>(sorted_dates.size());
    int start_day = std::max(0, total_days - window_size);

    std::vector<std::string> window_dates;

    for (int i = start_day; i < total_days; ++i) {
        window_dates.push_back(sorted_dates[i]);
    }

    std::map<std::string, std::vector<int>> daily_queries;

    for (const auto& pair : raw_counts) {
        const std::string& query = pair.first;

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

    std::vector<TrendItem> top50 =
        analyzer.analyze(daily_queries, 50);

    std::vector<TrendItem> top10 =
        analyzer.selectTop10(top50, 10);

    std::cout << std::fixed << std::setprecision(2);

    std::cout << "\n========================================\n";
    std::cout << "       ТОП-50 РАСТУЩИХ ЗАПРОСОВ\n";
    std::cout << "========================================\n";

    std::cout << "Всего проанализировано запросов: "
              << daily_queries.size() << "\n";

    std::cout << "Найдено перспективных запросов: "
              << top50.size() << "\n";

    std::cout << "\n========================================\n";
    std::cout << "       ТОП-10 РЕКОМЕНДАЦИЙ\n";
    std::cout << "========================================\n\n";

    for (size_t i = 0; i < top10.size(); ++i) {
        const TrendItem& item = top10[i];

        QueryStats stats = calculateStats(
            daily_queries[item.query]
        );

        std::cout << i + 1 << ". " << item.query << "\n";
        std::cout << "   Рейтинг: "
                  << item.score * 100 << "/100\n";
        std::cout << "   Рост спроса: "
                  << item.growth * 100 << "%\n";
        std::cout << "   Устойчивость роста: "
                  << item.consistency * 100 << "%\n";
        std::cout << "   Средний спрос за 14 дней: "
                  << stats.average << "\n";
        std::cout << "   Средний спрос за последние 7 дней: "
                  << item.recent_volume << "\n";
        std::cout << "   Максимум за день: "
                  << stats.maximum << "\n";
        std::cout << "   Минимум за день: "
                  << stats.minimum << "\n";
        std::cout << "   Изменение за период: "
                  << stats.growth << "%\n";
        std::cout << "   Причина рекомендации: "
                  << item.explanation << "\n";
        std::cout << "----------------------------------------\n";
    }

    if (top10.empty()) {
        std::cout << "Подходящих трендовых запросов не найдено."
                  << std::endl;
    }
    return 0;
}
