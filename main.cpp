<<<<<<< HEAD
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

static std::vector<std::string> splitCSV(const std::string& line) {
    std::vector<std::string> result;
    std::string cell;
    bool in_quotes = false;
    for (char c : line) {
        if (c == '"') in_quotes = !in_quotes;
        else if (c == ',' && !in_quotes) { result.push_back(cell); cell.clear(); }
        else cell += c;
    }
    result.push_back(cell);
    if (!result.empty() && !result.back().empty() && result.back().back() == '\r')
        result.back().pop_back();
    return result;
}

static std::string csvEscape(const std::string& s) {
    bool need = s.find_first_of(",\"\n\r") != std::string::npos;
    if (!need) return s;
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') out += "\"\"";
        else out += c;
    }
    out += "\"";
    return out;
}

static int findColumn(const std::vector<std::string>& header,
                      const std::vector<std::string>& candidates) {
    for (int i = 0; i < (int)header.size(); ++i) {
        std::string h = header[i];
        std::transform(h.begin(), h.end(), h.begin(),
                       [](unsigned char c){ return std::tolower(c); });
        for (const auto& c : candidates)
            if (h == c) return i;
    }
    return -1;
}

// UTF-8 lower-case для русских букв (А-Я, Ё -> а-я, ё)
static std::string toLowerRu(std::string s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ) {
        unsigned char c = s[i];
        if (c < 128) {
            out += (char)std::tolower(c);
            ++i;
        } else if (i + 1 < s.size()) {
            unsigned char c1 = s[i], c2 = s[i + 1];
            if (c1 == 0xD0 && c2 >= 0x90 && c2 <= 0xAF) {
                out += (char)0xD0;
                out += (char)(c2 + 0x20);
            } else if (c1 == 0xD0 && c2 == 0x81) { // Ё
                out += (char)0xD1;
                out += (char)0x91;
            } else {
                out += s.substr(i, 2);
            }
            i += 2;
        } else {
            out += s[i++];
        }
    }
    return out;
}

// Фильтр товаров повседневного спроса (FMCG-база, бытовая химия и т.п.)
static bool isStapleProduct(const std::string& name) {
    if (name.empty()) return false;
    std::string n = toLowerRu(name);

    static const std::vector<std::string> keywords = {
        "туалетная бумага", "бумага туалетная", "туалетн",
        "батон", "хлеб", "молоко", "яйц", "яйцо",
        "салфетк", "бумажные полотенца", "пакет",
        "сметан", "творог", "кефир", "йогурт",
        "соль", "сахар", "греч", "рис ", "макарон",
        "картоф", "морков", "капуст", "лук ", "огурц", "помидор",
        "куриное филе", "курин", "масло ",
        "сыр ", "вода питьевая", "вода, 19 л",
        "зубная паста", "мыло", "шампунь", "гель для душа",
        "стиральный порошок", "средство для мытья", "чистящ",
        "корм для", "наполнитель"
    };

    for (const auto& kw : keywords) {
        if (n.find(kw) != std::string::npos) return true;
    }
    return false;
}

struct TrendRow {
    std::string sku;
    double value = 0.0;   // recent / today
    double base  = 0.0;
    double growth = 0.0;
    double delta = 0.0;
    double score = 0.0;   // Balanced Trend Score
    bool matched = false;
};

struct EvalPoint {
    int ci = 0;
    std::string date;
    std::string label;
    std::string group;
};

struct EvalResult {
    EvalPoint ep;
    int matched = 0;
    int total_actual = 0;
    int total_pred = 0;
    double precision_pct = 0.0;
    double pred_hit_pct = 0.0;
    int top1_hit = 0;
    std::string top_pred_sku;
    std::string top_pred_name;
    std::string top_actual_sku;
    std::string top_actual_name;
    std::string matched_skus;
};

int main(int argc, char* argv[]) {
    std::string items_path = (argc > 1) ? argv[1] : "/mnt/d/data/agg_items.csv";
    std::string prod_path  = (argc > 2) ? argv[2] : "/mnt/d/data/product_information.csv";
    std::string viz_dir    = (argc > 3) ? argv[3] : "/mnt/d/data/viz";

    std::error_code ec;
    std::filesystem::create_directories(viz_dir, ec);

    // ---------- Справочник товаров ----------
    std::unordered_map<std::string, std::string> sku_to_name;
    {
        std::ifstream pf(prod_path);
        if (pf.is_open()) {
            std::string hline;
            if (std::getline(pf, hline)) {
                auto ph = splitCSV(hline);
                int ps = findColumn(ph, {"sku","item_id","product_id"});
                int pn = findColumn(ph, {"name","title","product_name"});
                if (ps != -1 && pn != -1) {
                    std::string line;
                    while (std::getline(pf, line)) {
                        if (line.empty()) continue;
                        auto c = splitCSV(line);
                        if ((int)c.size() > std::max(ps, pn))
                            sku_to_name[c[ps]] = c[pn];
                    }
                }
            }
        }
    }

    // ---------- Загрузка agg_items.csv ----------
    std::ifstream file(items_path);
    if (!file.is_open()) {
        std::cerr << "Ошибка: не открыт " << items_path << "\n";
        return 1;
    }
    std::string header_line;
    if (!std::getline(file, header_line)) { std::cerr << "пустой файл\n"; return 1; }
    auto header = splitCSV(header_line);

    int sku_idx   = findColumn(header, {"sku","item_id","product_id","sku_id"});
    int date_idx  = findColumn(header, {"date"});
    int count_idx = findColumn(header, {"count","cnt","frequency","score"});
    if (sku_idx == -1 || date_idx == -1 || count_idx == -1) {
        std::cerr << "Ожидались sku, date, count\n";
=======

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
>>>>>>> 44b01ace51cbdaf797c58bf16e7f78597aa7d920
        return 1;
    }

    std::map<std::string, std::map<std::string, int>> raw_counts;
<<<<<<< HEAD
=======
    std::set<std::string> unique_dates;

>>>>>>> 44b01ace51cbdaf797c58bf16e7f78597aa7d920
    std::string line;
    while (std::getline(file, line)) {
<<<<<<< HEAD
        if (line.empty()) continue;
        auto c = splitCSV(line);
        if ((int)c.size() <= std::max({sku_idx, date_idx, count_idx})) continue;
        if (c[sku_idx].empty() || c[date_idx].empty()) continue;
        int cnt = 0;
        try { cnt = std::stoi(c[count_idx]); } catch (...) { continue; }
        if (cnt <= 0) continue;
        raw_counts[c[sku_idx]][c[date_idx]] += cnt;
=======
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
>>>>>>> 44b01ace51cbdaf797c58bf16e7f78597aa7d920
    }

    file.close();
    if (raw_counts.empty()) { std::cerr << "нет данных\n"; return 1; }

<<<<<<< HEAD
    // ---------- Даты ----------
    std::set<std::string> all_dates;
    for (const auto& kv : raw_counts)
        for (const auto& d : kv.second) all_dates.insert(d.first);
    std::vector<std::string> dates(all_dates.begin(), all_dates.end());
    std::sort(dates.begin(), dates.end());
=======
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
>>>>>>> 44b01ace51cbdaf797c58bf16e7f78597aa7d920

    std::unordered_map<std::string, int> date_to_ci;
    for (int i = 0; i < (int)dates.size(); ++i) date_to_ci[dates[i]] = i;

<<<<<<< HEAD
    // ---------- Параметры (усилены пороги против шума) ----------
    const int    BASE_W            = 7;
    const int    REC_W             = 3;
    const int    EVAL_ROLLING_DAYS = 7;
    const double MIN_BASE          = 35.0;
    const double MIN_RECENT        = 45.0;
    const double MIN_ACTUAL        = 40.0;
    const double MIN_GROWTH        = 0.20;
    const double MIN_DELTA         = 25.0;
    const double ALPHA             = 10.0;
    const int    MIN_ACTIVE_DAYS   = 6;
    const int    MIN_RECENT_DAYS   = 2;
    const double ACCEL_MIN         = 0.80;

    std::cout << "Уникальных предметов (SKU): " << raw_counts.size() << "\n";
    std::cout << "Диапазон дат: " << dates.front() << " .. " << dates.back() << "\n";

    auto getCount = [&](const std::string& sku, int di) -> double {
        if (di < 0 || di >= (int)dates.size()) return 0.0;
        auto itSku = raw_counts.find(sku);
        if (itSku == raw_counts.end()) return 0.0;
        auto itD = itSku->second.find(dates[di]);
        return (itD == itSku->second.end()) ? 0.0 : (double)itD->second;
    };

    auto avgRange = [&](const std::string& sku, int s, int e) -> double {
        s = std::max(0, s);
        e = std::min((int)dates.size(), e);
        if (e <= s) return 0.0;
        double sum = 0.0;
        for (int i = s; i < e; ++i) sum += getCount(sku, i);
        return sum / (e - s);
    };

    auto activeDays = [&](const std::string& sku, int s, int e) -> int {
        s = std::max(0, s);
        e = std::min((int)dates.size(), e);
        int cnt = 0;
        for (int i = s; i < e; ++i) if (getCount(sku, i) >= 1.0) ++cnt;
        return cnt;
    };

    auto recentAbove = [&](const std::string& sku, int s, int e, double base) -> int {
        s = std::max(0, s);
        e = std::min((int)dates.size(), e);
        int cnt = 0;
        for (int i = s; i < e; ++i) if (getCount(sku, i) > base * 1.15) ++cnt;
        return cnt;
    };

    auto nameOf = [&](const std::string& sku) -> std::string {
        auto it = sku_to_name.find(sku);
        return (it != sku_to_name.end()) ? it->second : "";
    };

    // Сбалансированный скор: подавляет микробазу и шум, поощряет крупные устойчивые всплески
    auto calcScore = [](double delta, double value) -> double {
        if (delta <= 0.0 || value <= 0.0) return 0.0;
        return std::sqrt(delta) * std::log1p(value);
    };

    auto sortRows = [](std::vector<TrendRow>& rows) {
        std::sort(rows.begin(), rows.end(), [](const TrendRow& a, const TrendRow& b) {
            if (a.score != b.score) return a.score > b.score;
            if (a.growth != b.growth) return a.growth > b.growth;
            return a.value > b.value;
        });
    };

    auto predictFor = [&](int ci) -> std::vector<TrendRow> {
        if (ci < 3) return {};
        int recent_end   = ci;
        int recent_start = std::max(0, ci - REC_W);
        int recent_len   = recent_end - recent_start;
        if (recent_len < 2) return {};

        int base_end   = recent_start;
        int base_start = std::max(0, base_end - BASE_W);
        int base_len   = base_end - base_start;
        if (base_len < 3) return {};

        int req_active = std::min(MIN_ACTIVE_DAYS, base_len);
        int req_recent_days = std::min(MIN_RECENT_DAYS, recent_len);

        std::vector<TrendRow> rows;
        for (const auto& kv : raw_counts) {
            const std::string& sku = kv.first;
            std::string nm = nameOf(sku);
            if (isStapleProduct(nm)) continue; // исключаем повседневные товары

            double base = avgRange(sku, base_start, base_end);
            if (base < MIN_BASE) continue;
            if (activeDays(sku, base_start, base_end) < req_active) continue;

            double recent = avgRange(sku, recent_start, recent_end);
            if (recent < MIN_RECENT) continue;

            double delta = recent - base;
            if (delta < MIN_DELTA) continue;

            double growth = delta / (base + ALPHA);
            if (growth < MIN_GROWTH) continue;
            if (recentAbove(sku, recent_start, recent_end, base) < req_recent_days) continue;

            double last_day = getCount(sku, ci - 1);
            if (last_day < recent * ACCEL_MIN) continue;
            if (last_day < base * 1.15) continue;

            TrendRow r;
            r.sku = sku;
            r.value = recent;
            r.base = base;
            r.growth = growth;
            r.delta = delta;
            r.score = calcScore(delta, recent);
            rows.push_back(r);
        }
        sortRows(rows);
        return rows;
    };

    auto actualFor = [&](int ci) -> std::vector<TrendRow> {
        if (ci < 4) return {};
        int base_end   = ci - REC_W;
        if (base_end < 3) return {};
        int base_start = std::max(0, base_end - BASE_W);
        int base_len   = base_end - base_start;
        if (base_len < 3) return {};

        std::vector<TrendRow> rows;
        for (const auto& kv : raw_counts) {
            const std::string& sku = kv.first;
            std::string nm = nameOf(sku);
            if (isStapleProduct(nm)) continue;

            double base = avgRange(sku, base_start, base_end);
            if (base < MIN_BASE) continue;

            double today = getCount(sku, ci);
            if (today < MIN_ACTUAL) continue;

            // Требуем устойчивости: вчера товар уже был выше базы (не однодневный всплеск)
            double yesterday = getCount(sku, ci - 1);
            if (yesterday < base * 1.10) continue;

            double delta = today - base;
            if (delta < MIN_DELTA) continue;

            double growth = delta / (base + ALPHA);
            if (growth < MIN_GROWTH) continue;

            TrendRow r;
            r.sku = sku;
            r.value = today;
            r.base = base;
            r.growth = growth;
            r.delta = delta;
            r.score = calcScore(delta, today);
            rows.push_back(r);
        }
        sortRows(rows);
        return rows;
    };

    auto show = [&](const std::string& sku) -> std::string {
        auto it = sku_to_name.find(sku);
        return (it != sku_to_name.end()) ? sku + " — " + it->second : sku;
    };

    // ---------- Точки оценки ----------
    struct SpecialDate { std::string date; std::string label; std::string group; };

    std::vector<SpecialDate> specials = {
        {"2024-03-07", "Предпраздничный день (8 Марта)", "holiday"},
        {"2024-03-08", "8 Марта (Международный женский день)", "holiday"},
        {"2024-04-30", "Предпраздничный день (1 Мая)", "holiday"},
        {"2024-05-01", "1 Мая (Праздник Весны и Труда)", "holiday"},
        {"2024-05-08", "Предпраздничный день (9 Мая)", "holiday"},
        {"2024-05-09", "9 Мая (День Победы)", "holiday"},
        {"2024-05-10", "Выходной день после 9 Мая", "holiday"},
        {"2024-03-15", "Контрольный обычный день (март)", "regular"},
        {"2024-04-15", "Контрольный обычный день (апрель)", "regular"},
        {"2024-05-15", "Контрольный обычный день (май)", "regular"}
    };

    std::map<int, EvalPoint> eval_map;
    int n_dates = (int)dates.size();
    int roll_start = std::max(0, n_dates - EVAL_ROLLING_DAYS);
    for (int ci = roll_start; ci < n_dates; ++ci) {
        eval_map[ci] = {ci, dates[ci], "Последние дни (rolling)", "rolling"};
    }

    for (const auto& sp : specials) {
        auto it = date_to_ci.find(sp.date);
        if (it == date_to_ci.end()) continue;
        int ci = it->second;
        if (ci < REC_W + 4) continue;
        auto eit = eval_map.find(ci);
        if (eit == eval_map.end()) {
            eval_map[ci] = {ci, sp.date, sp.label, sp.group};
        } else {
            if (eit->second.group.find(sp.group) == std::string::npos)
                eit->second.group += "+" + sp.group;
            if (eit->second.label.find(sp.label) == std::string::npos)
                eit->second.label += "; " + sp.label;
        }
    }

    std::vector<EvalPoint> eval_points;
    for (const auto& kv : eval_map) eval_points.push_back(kv.second);

    // ---------- Прогон оценки ----------
    std::vector<EvalResult> results;
    results.reserve(eval_points.size());

    for (const auto& ep : eval_points) {
        auto pred   = predictFor(ep.ci);
        auto actual = actualFor(ep.ci);
        int K_pred   = std::min<int>(10, (int)pred.size());
        int K_actual = std::min<int>(10, (int)actual.size());

        std::set<std::string> actual_top;
        for (int i = 0; i < K_actual; ++i) actual_top.insert(actual[i].sku);

        int matched = 0;
        std::string matched_skus;
        for (int i = 0; i < K_pred; ++i) {
            if (actual_top.count(pred[i].sku)) {
                pred[i].matched = true;
                ++matched;
                if (!matched_skus.empty()) matched_skus += ";";
                matched_skus += pred[i].sku;
            }
        }
        for (int i = 0; i < K_actual; ++i) {
            bool in_pred = std::any_of(pred.begin(), pred.begin() + K_pred,
                [&](const TrendRow& r){ return r.sku == actual[i].sku; });
            actual[i].matched = in_pred;
        }

        EvalResult er;
        er.ep = ep;
        er.matched = matched;
        er.total_actual = K_actual;
        er.total_pred = K_pred;
        er.precision_pct = K_actual ? 100.0 * matched / K_actual : 0.0;
        er.pred_hit_pct  = K_pred   ? 100.0 * matched / K_pred   : 0.0;
        er.top1_hit = (K_pred > 0 && actual_top.count(pred[0].sku)) ? 1 : 0;
        if (K_pred > 0) {
            er.top_pred_sku = pred[0].sku;
            er.top_pred_name = nameOf(pred[0].sku);
        }
        if (K_actual > 0) {
            er.top_actual_sku = actual[0].sku;
            er.top_actual_name = nameOf(actual[0].sku);
        }
        er.matched_skus = matched_skus;
        results.push_back(er);
    }

    // ---------- backtest.csv ----------
    {
        std::ofstream bt(viz_dir + "/backtest.csv");
        bt << "date,group,label,matched,total_actual,total_pred,precision_pct,pred_hit_pct,"
              "top1_hit,top_pred_sku,top_pred_name,top_actual_sku,top_actual_name,matched_skus\n";
        for (const auto& r : results) {
            bt << r.ep.date << ","
               << csvEscape(r.ep.group) << ","
               << csvEscape(r.ep.label) << ","
               << r.matched << ","
               << r.total_actual << ","
               << r.total_pred << ","
               << std::fixed << std::setprecision(2) << r.precision_pct << ","
               << r.pred_hit_pct << ","
               << r.top1_hit << ","
               << csvEscape(r.top_pred_sku) << ","
               << csvEscape(r.top_pred_name) << ","
               << csvEscape(r.top_actual_sku) << ","
               << csvEscape(r.top_actual_name) << ","
               << csvEscape(r.matched_skus) << "\n";
        }
        bt.close();
    }

    // ---------- Сводные метрики ----------
    auto count_group = [&](const std::string& g) -> int {
        int c = 0;
        for (const auto& r : results)
            if (r.ep.group.find(g) != std::string::npos) ++c;
        return c;
    };
    auto avg_group = [&](const std::string& g) -> double {
        double s = 0.0; int c = 0;
        for (const auto& r : results)
            if (r.ep.group.find(g) != std::string::npos) { s += r.precision_pct; ++c; }
        return c ? s / c : 0.0;
    };

    double overall_precision = 0.0, overall_pred_hit = 0.0;
    int n_eval = (int)results.size();
    int cnt_ge50 = 0, cnt_ge30 = 0, cnt_zero = 0, cnt_top1 = 0;
    for (const auto& r : results) {
        overall_precision += r.precision_pct;
        overall_pred_hit  += r.pred_hit_pct;
        if (r.precision_pct >= 50.0) ++cnt_ge50;
        if (r.precision_pct >= 30.0) ++cnt_ge30;
        if (r.precision_pct == 0.0)  ++cnt_zero;
        cnt_top1 += r.top1_hit;
    }
    if (n_eval > 0) {
        overall_precision /= n_eval;
        overall_pred_hit  /= n_eval;
    }

    double rolling_avg = avg_group("rolling");
    double holiday_avg = avg_group("holiday");
    double regular_avg = avg_group("regular");
    int n_rolling = count_group("rolling");
    int n_holiday = count_group("holiday");
    int n_regular = count_group("regular");

    double days_ge50_pct = n_eval ? 100.0 * cnt_ge50 / n_eval : 0.0;
    double days_ge30_pct = n_eval ? 100.0 * cnt_ge30 / n_eval : 0.0;
    double days_zero_pct = n_eval ? 100.0 * cnt_zero / n_eval : 0.0;
    double top1_hit_pct  = n_eval ? 100.0 * cnt_top1 / n_eval : 0.0;
    double random_baseline_pct = 100.0 * 10.0 / raw_counts.size();
    double lift_vs_random = (random_baseline_pct > 0) ? (overall_precision / random_baseline_pct) : 0.0;

    {
        std::ofstream sm(viz_dir + "/summary.csv");
        sm << "metric,value,unit\n";
        sm << "evaluated_dates_count," << n_eval << ",count\n";
        sm << "unique_skus_count," << raw_counts.size() << ",count\n";
        sm << std::fixed << std::setprecision(2);
        sm << "overall_precision_pct," << overall_precision << ",%\n";
        sm << "rolling_precision_pct," << rolling_avg << ",%\n";
        sm << "holiday_precision_pct," << holiday_avg << ",%\n";
        sm << "regular_precision_pct," << regular_avg << ",%\n";
        sm << "overall_pred_hit_pct," << overall_pred_hit << ",%\n";
        sm << "top1_hit_rate_pct," << top1_hit_pct << ",%\n";
        sm << "days_ge_50_pct," << days_ge50_pct << ",%\n";
        sm << "days_ge_30_pct," << days_ge30_pct << ",%\n";
        sm << "days_zero_pct," << days_zero_pct << ",%\n";
        sm << "random_baseline_pct," << random_baseline_pct << ",%\n";
        sm << "lift_vs_random_x," << lift_vs_random << ",x\n";
        sm << "rolling_dates_count," << n_rolling << ",count\n";
        sm << "holiday_dates_count," << n_holiday << ",count\n";
        sm << "regular_dates_count," << n_regular << ",count\n";
        sm.close();
    }

    auto print_group = [&](const std::string& group_key, const std::string& title) {
        std::cout << "\n=== " << title << " ===\n";
        std::cout << "Дата\tСовпало\tPrec@10\tДоля в прогнозе\tTop-1\n";
        for (const auto& r : results) {
            if (r.ep.group.find(group_key) == std::string::npos) continue;
            std::cout << r.ep.date << "\t"
                      << r.matched << "/" << r.total_actual << "\t"
                      << std::fixed << std::setprecision(1) << r.precision_pct << "%\t"
                      << r.pred_hit_pct << "%\t"
                      << (r.top1_hit ? "100%" : "0%");
            if (group_key == "holiday" && r.ep.group.find("holiday") != std::string::npos)
                std::cout << "\t" << r.ep.label;
            std::cout << "\n";
        }
        if (group_key == "rolling")
            std::cout << "Средний Prec@10 (rolling): " << std::fixed << std::setprecision(2) << rolling_avg << "%\n";
        else if (group_key == "holiday")
            std::cout << "Средний Prec@10 (праздники): " << holiday_avg << "%\n";
        else if (group_key == "regular")
            std::cout << "Средний Prec@10 (контроль): " << regular_avg << "%\n";
    };

    print_group("rolling", "БЭКТЕСТ: ПОСЛЕДНИЕ 7 ДНЕЙ (ROLLING)");
    print_group("holiday", "БЭКТЕСТ: ПРАЗДНИЧНЫЕ И ПРЕДПРАЗДНИЧНЫЕ ДНИ");
    print_group("regular", "БЭКТЕСТ: КОНТРОЛЬНЫЕ ОБЫЧНЫЕ ДНИ");

    // ---------- Последний день ----------
    int last_ci = n_dates - 1;
    auto pred_last   = predictFor(last_ci);
    auto actual_last = actualFor(last_ci);
    int K_pred_last   = std::min<int>(10, (int)pred_last.size());
    int K_actual_last = std::min<int>(10, (int)actual_last.size());

    std::set<std::string> actual_top_last;
    for (int i = 0; i < K_actual_last; ++i) actual_top_last.insert(actual_last[i].sku);

    int matched_last = 0;
    for (int i = 0; i < K_pred_last; ++i) {
        if (actual_top_last.count(pred_last[i].sku)) {
            pred_last[i].matched = true;
            ++matched_last;
        }
    }
    for (int i = 0; i < K_actual_last; ++i) {
        bool in_pred = std::any_of(pred_last.begin(), pred_last.begin() + K_pred_last,
            [&](const TrendRow& r){ return r.sku == actual_last[i].sku; });
        actual_last[i].matched = in_pred;
    }

    double p_last_pct = K_actual_last ? 100.0 * matched_last / K_actual_last : 0.0;
    double pred_hit_last_pct = K_pred_last ? 100.0 * matched_last / K_pred_last : 0.0;

    {
        std::ofstream fp(viz_dir + "/forecast_last_day.csv");
        fp << "date,rank,sku,name,recent,base,growth_pct,matched,hit_pct\n";
        for (int i = 0; i < K_pred_last; ++i) {
            const auto& r = pred_last[i];
            fp << dates[last_ci] << "," << (i + 1) << ","
               << csvEscape(r.sku) << "," << csvEscape(nameOf(r.sku)) << ","
               << std::fixed << std::setprecision(1) << r.value << ","
               << r.base << ","
               << std::setprecision(2) << (r.growth * 100.0) << ","
               << (r.matched ? 1 : 0) << ","
               << (r.matched ? 100.0 : 0.0) << "\n";
        }
        fp.close();

        std::ofstream fa(viz_dir + "/actual_last_day.csv");
        fa << "date,rank,sku,name,today,base,growth_pct,matched,hit_pct\n";
        for (int i = 0; i < K_actual_last; ++i) {
            const auto& r = actual_last[i];
            fa << dates[last_ci] << "," << (i + 1) << ","
               << csvEscape(r.sku) << "," << csvEscape(nameOf(r.sku)) << ","
               << std::fixed << std::setprecision(1) << r.value << ","
               << r.base << ","
               << std::setprecision(2) << (r.growth * 100.0) << ","
               << (r.matched ? 1 : 0) << ","
               << (r.matched ? 100.0 : 0.0) << "\n";
        }
        fa.close();
    }

    std::cout << "\n=== ФАКТИЧЕСКИЙ ТРЕНД-ТОП-" << K_actual_last
              << " ЗА " << dates[last_ci] << " ===\n";
    for (int i = 0; i < K_actual_last; ++i) {
        const auto& r = actual_last[i];
        std::cout << "  " << (i + 1) << ". " << show(r.sku)
                  << " (today=" << (int)r.value
                  << ", base=" << std::fixed << std::setprecision(1) << r.base
                  << ", рост=" << (r.growth >= 0 ? "+" : "")
                  << r.growth * 100.0 << "%"
                  << ", попал в прогноз: " << (r.matched ? "100%" : "0%") << ")\n";
    }

    std::cout << "\n=== ПРОГНОЗ ТРЕНД-ТОП-" << K_pred_last << " ===\n";
    for (int i = 0; i < K_pred_last; ++i) {
        const auto& r = pred_last[i];
        std::cout << "  " << (i + 1) << ". " << show(r.sku)
                  << " (recent=" << std::fixed << std::setprecision(1) << r.value
                  << ", base=" << r.base
                  << ", импульс=" << (r.growth >= 0 ? "+" : "")
                  << r.growth * 100.0 << "%"
                  << ", совпал с фактом: " << (r.matched ? "100%" : "0%") << ")\n";
    }

    std::cout << "\n=== ПРОВЕРКА ПОСЛЕДНЕГО ДНЯ (" << dates[last_ci] << ") ===\n";
    std::cout << "Совпало: " << matched_last << " из " << K_actual_last
              << " — Precision@10: " << std::fixed << std::setprecision(2) << p_last_pct << "%\n";
    std::cout << "Доля угаданных среди предсказанных: " << pred_hit_last_pct << "%\n";

    {
        std::ofstream out(viz_dir + "/top10_skus.txt");
        for (int i = 0; i < K_pred_last; ++i) out << pred_last[i].sku << "\n";
        std::ofstream out2(viz_dir + "/top10_actual.txt");
        for (int i = 0; i < K_actual_last; ++i) out2 << actual_last[i].sku << "\n";
    }

    std::string verdict;
    if (overall_precision >= 50.0) verdict = "отлично";
    else if (overall_precision >= 35.0) verdict = "хорошо / эффективно";
    else if (overall_precision >= 20.0) verdict = "удовлетворительно";
    else verdict = "слабо";

    std::cout << "\n=== ИТОГОВАЯ ОЦЕНКА РАБОТЫ ПРОГРАММЫ (в %) ===\n";
    std::cout << "Проверено дат: " << n_eval
              << " (rolling: " << n_rolling
              << ", праздники: " << n_holiday
              << ", контроль: " << n_regular << ")\n";
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Средняя точность Precision@10 по всем датам: " << overall_precision << "%\n";
    std::cout << "  - Последние 7 дней (rolling): " << rolling_avg << "%\n";
    std::cout << "  - Праздничные/предпраздничные дни: " << holiday_avg << "%\n";
    std::cout << "  - Контрольные обычные дни: " << regular_avg << "%\n";
    std::cout << "Доля угаданных среди предсказанных (Pred Hit@10): " << overall_pred_hit << "%\n";
    std::cout << "Top-1 попадание в фактический топ-10: " << top1_hit_pct << "% дат\n";
    std::cout << "Дни с точностью >= 50%: " << days_ge50_pct << "% дат\n";
    std::cout << "Дни с точностью >= 30%: " << days_ge30_pct << "% дат\n";
    std::cout << "Дни с точностью 0%: " << days_zero_pct << "% дат\n";
    std::cout << "Случайный baseline (10 из " << raw_counts.size() << " SKU): "
              << std::setprecision(4) << random_baseline_pct << "%\n";
    std::cout << std::setprecision(1) << "Превышение над случайным выбором: в "
              << lift_vs_random << " раз\n";
    std::cout << "\nВывод: программа в целом работает " << verdict
              << " — средняя точность " << std::setprecision(2) << overall_precision
              << "% против случайного baseline " << std::setprecision(4) << random_baseline_pct
              << "%. На праздничных датах точность " << holiday_avg
              << "%, на обычных контрольных — " << regular_avg
              << "%, на последних 7 днях — " << rolling_avg << "%.\n";
    std::cout << "Файлы визуализации и отчётов: " << viz_dir << "\n";

=======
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
>>>>>>> 44b01ace51cbdaf797c58bf16e7f78597aa7d920
    return 0;
}
