# OzonPracticeTeam4
## 📈 Ozon Fresh: Trend Items Analyzer

![Precision@10](https://img.shields.io/badge/Precision@10-50.00%25-brightgreen)
![Rolling](https://img.shields.io/badge/Rolling%207d-52.86%25-blue)
![Holidays](https://img.shields.io/badge/Holidays-45.00%25-orange)
![Control](https://img.shields.io/badge/Control-53.33%25-green)
![SKU](https://img.shields.io/badge/SKU-193%20808-purple)
![C++](https://img.shields.io/badge/C++-17-00599C?logo=cplusplus&logoColor=white)
![Python](https://img.shields.io/badge/Python-3.9%2B-3776AB?logo=python&logoColor=white)

Модуль помогает бизнесу ежедневно выделять **Топ-10 трендовых предметов (SKU)** (на ранних этапах — и поисковых запросов), интерес к которым стремительно растёт, отсеивая базовые повседневные потребности (хлеб, молоко, яйца, туалетная бумага) и случайный шум. Логика написана на **C++17**, подготовка данных и визуализация — на **Python + DuckDB**.

---

## 📊 Результаты (2024-03-01 .. 2024-05-31)

![Динамика трендов и бэктест](reports/top10_trends.png)

| Метрика | Значение |
|---|---:|
| **Общий Precision@10** | **50.00%** |
| Rolling (последние 7 дней) | **52.86%** |
| Праздники / предпраздничные | **45.00%** |
| Контрольные обычные дни | **53.33%** |
| Top-1 попадание в фактический топ-10 | **81.2% дат** |
| Превышение над случайным выбором | **9690×** |
| Уникальных SKU | **193 808** |

📄 **Полные отчёты и данные:**
- [Markdown-отчёт](reports/report.md)
- [HTML-отчёт (открыть локально / через GitHub Pages)](reports/report.html)
- [Бэктест CSV](reports/backtest.csv)
- [Сводка CSV](reports/summary.csv)
- [Прогноз последнего дня CSV](reports/forecast_last_day.csv)
- [Факт последнего дня CSV](reports/actual_last_day.csv)

> Если GitHub Pages включён на `main / (root)`, HTML-версия доступна по адресу:
> **https://suniess.github.io/-OzonPracticeTeam4/** *(логин `SunIess` — с заглавной `I`, не `l`)*.

---

## 🧠 Понятие трендового предмета / запроса

**Трендовый предмет / запрос** — объект с максимальным итоговым скором за скользящее окно, не отсеянный фильтрами базовых потребностей, нестабильности и шума.

Базовая формула с угасающими весами:

\[
 Score = \sum_{i=0}^{N} (Count_i \times e^{-\lambda \cdot days\_ago}) 
\]

*`Count_i` — взвешенная активность по предмету в день, `lambda = 0.231` (период полураспада ~3 дня).*

Итоговая сортировка устойчивых всплесков:

\[
 BalancedScore = \sqrt{\Delta} \times \ln(1 + Recent), \quad \Delta = Recent - Base
\]

Для каждого топа формируется понятное объяснение: `base`, `recent/today`, `growth %`, `delta`, флаг совпадения `100% / 0%` и итоговый вывод в `%`.

---

## 🛠 Как мы это реализовали

1. **Отсев базовых потребностей:**
   - семантический фильтр `isStapleProduct` (хлеб, батон, молоко, яйца, туалетная бумага, салфетки, соль, сахар, корм, мыло и т.п.);
   - стабильность базы: `base >= 35`, активность минимум 6 из 7 дней.
2. **Удаление шума и однодневных всплесков:**
   - `MIN_BASE = 35`, `MIN_RECENT = 45`, `MIN_ACTUAL = 40`, `MIN_DELTA = 25`, `growth >= 20%`;
   - устойчивость импульса: ≥ 2 из 3 дней выше `base * 1.15`;
   - запрет разворота: вчера `>= recent * 0.80` и `>= base * 1.15`.
3. **Веса действий и затухание:**
   - `view = 1`, `click = 2`, `favorite = 3`, `to_cart = 5`;
   - экспоненциальное затухание по свежести дней.
4. **Реальный формат Ozon:**
   - Parquet с Hive-партиционированием (`date=.../action_type=.../part-*.parquet`);
   - `scripts/prepare_data.py` на DuckDB потоково агрегирует в `agg_items.csv` и `product_information.csv`;
   - тяжёлые данные — на внешнем диске (`D:\data` / `/mnt/d/data`), в Git не коммитятся.

### Схема пайплайна

```mermaid
flowchart LR
    A[Parquet<br/>date=.../action_type=...] -->|DuckDB<br/>prepare_data.py| B[agg_items.csv<br/>sku,date,count]
    B -->|C++17<br/>main.cpp| C[8 фильтров +<br/>Balanced Score]
    C --> D[forecast / actual<br/>backtest.csv / summary.csv]
    D -->|Python<br/>visualize.py| E[report.md / report.html<br/>top10_trends.png]
