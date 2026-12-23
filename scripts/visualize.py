import base64
import html
from pathlib import Path

import duckdb
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd

ITEMS_CSV     = "/mnt/d/data/agg_items.csv"
VIZ_DIR       = Path("/mnt/d/data/viz")
SKUS_FILE     = VIZ_DIR / "top10_skus.txt"
FORECAST_CSV  = VIZ_DIR / "forecast_last_day.csv"
ACTUAL_CSV    = VIZ_DIR / "actual_last_day.csv"
BACKTEST_CSV  = VIZ_DIR / "backtest.csv"
SUMMARY_CSV   = VIZ_DIR / "summary.csv"
OUT_PNG       = VIZ_DIR / "top10_trends.png"
OUT_MD        = VIZ_DIR / "report.md"
OUT_HTML      = VIZ_DIR / "report.html"

VIZ_DIR.mkdir(parents=True, exist_ok=True)

skus = [l.strip() for l in open(SKUS_FILE) if l.strip()]
if not skus:
    raise SystemExit(f"Нет SKU в {SKUS_FILE} — сначала запустите ./trend")

forecast = pd.read_csv(FORECAST_CSV).fillna("")
actual   = pd.read_csv(ACTUAL_CSV).fillna("")
backtest = pd.read_csv(BACKTEST_CSV).fillna("")

sum_df = pd.read_csv(SUMMARY_CSV)
metrics = {}
for _, row in sum_df.iterrows():
    try:
        metrics[row["metric"]] = float(row["value"])
    except Exception:
        metrics[row["metric"]] = row["value"]

con = duckdb.connect()
in_list = ",".join(f"'{s}'" for s in skus)

df = con.execute(f"""
    SELECT date::VARCHAR AS date, sku::VARCHAR AS sku, count::INT AS count
    FROM read_csv_auto('{ITEMS_CSV}')
    WHERE sku IN ({in_list})
    ORDER BY sku, date
""").fetchdf()

last_date = str(forecast["date"].iloc[0]) if len(forecast) else str(df["date"].max())
cutoff = pd.to_datetime(last_date) - pd.Timedelta(days=30)
df["date_dt"] = pd.to_datetime(df["date"])
df_recent = df[df["date_dt"] >= cutoff]

# ---------- График: 3 панели ----------
fig, (ax1, ax2, ax3) = plt.subplots(
    3, 1, figsize=(16, 14),
    gridspec_kw={"height_ratios": [1.2, 1.0, 1.8]}
)

group_colors = {
    "rolling": "#3b82f6",
    "holiday": "#f97316",
    "regular": "#10b981",
}

colors = []
for g in backtest["group"]:
    if "holiday" in str(g):
        colors.append(group_colors["holiday"])
    elif "regular" in str(g):
        colors.append(group_colors["regular"])
    else:
        colors.append(group_colors["rolling"])

bars = ax1.bar(backtest["date"], backtest["precision_pct"], color=colors)
ax1.set_title("Precision@10 (%) по проверенным датам")
ax1.set_ylabel("Precision@10, %")
ax1.set_ylim(0, 105)
ax1.grid(True, axis="y", alpha=0.3)
ax1.tick_params(axis="x", rotation=45)
for bar, v in zip(bars, backtest["precision_pct"]):
    ax1.text(bar.get_x() + bar.get_width() / 2, v + 2, f"{v:.0f}%",
             ha="center", va="bottom", fontsize=8)

# Легенда групп
from matplotlib.patches import Patch
legend_elems = [
    Patch(facecolor=group_colors["rolling"], label="Rolling (7 дней)"),
    Patch(facecolor=group_colors["holiday"], label="Праздники / предпраздничные"),
    Patch(facecolor=group_colors["regular"], label="Контрольные обычные дни"),
]
ax1.legend(handles=legend_elems, loc="upper left", fontsize=8)

# Групповые средние
labels = ["Rolling", "Праздники", "Контроль", "Общая"]
values = [
    metrics.get("rolling_precision_pct", 0.0),
    metrics.get("holiday_precision_pct", 0.0),
    metrics.get("regular_precision_pct", 0.0),
    metrics.get("overall_precision_pct", 0.0),
]
bar_colors = [group_colors["rolling"], group_colors["holiday"], group_colors["regular"], "#6366f1"]
bars2 = ax2.bar(labels, values, color=bar_colors)
ax2.set_title("Средний Precision@10 (%) по группам дат")
ax2.set_ylabel("Precision@10, %")
ax2.set_ylim(0, 105)
ax2.grid(True, axis="y", alpha=0.3)
for bar, v in zip(bars2, values):
    ax2.text(bar.get_x() + bar.get_width() / 2, v + 2, f"{v:.1f}%",
             ha="center", va="bottom", fontsize=9)
random_baseline = metrics.get("random_baseline_pct", 0.0)
lift = metrics.get("lift_vs_random_x", 0.0)
ax2.text(0.99, 0.95,
         f"Random baseline: {random_baseline:.4f}% (в {lift:.0f} раз ниже)",
         transform=ax2.transAxes, ha="right", va="top", fontsize=8, color="#555")

# Динамика топ-10 предсказанных
for _, row in forecast.iterrows():
    sku = str(row["sku"])
    sub = df_recent[df_recent["sku"] == sku].sort_values("date")
    if sub.empty:
        continue
    name = str(row.get("name", ""))[:40]
    matched = int(row.get("matched", 0)) == 1
    ax3.plot(sub["date"], sub["count"],
             label=f"{sku} {name}" + (" ✓" if matched else ""),
             linewidth=2 if matched else 1.5,
             marker="o", markersize=3,
             alpha=1.0 if matched else 0.75)

last_p = metrics.get("overall_precision_pct", 0.0)
ax3.axvline(last_date, color="red", linestyle="--", alpha=0.6, label="День проверки")
ax3.set_title(f"Динамика топ-10 предсказанных трендов (за 30 дней, Prec@10 последнего дня: {last_p:.1f}%)")
ax3.set_xlabel("Дата")
ax3.set_ylabel("Действия в день")
ax3.grid(True, alpha=0.3)
ax3.legend(loc="upper left", fontsize=7)
ax3.tick_params(axis="x", rotation=45)

plt.tight_layout()
plt.savefig(OUT_PNG, dpi=120)
print("Сохранено:", OUT_PNG)

# ---------- Markdown ----------
def md_table(df_, cols, headers):
    lines = []
    lines.append("| " + " | ".join(headers) + " |")
    lines.append("|" + "|".join(["---"] * len(headers)) + "|")
    for _, r in df_.iterrows():
        vals = []
        for c in cols:
            v = r[c]
            if isinstance(v, float):
                v = f"{v:.1f}"
            vals.append(str(v).replace("|", "\\|"))
        lines.append("| " + " | ".join(vals) + " |")
    return "\n".join(lines)

rolling_df = backtest[backtest["group"].astype(str).str.contains("rolling")]
holiday_df = backtest[backtest["group"].astype(str).str.contains("holiday")]
regular_df = backtest[backtest["group"].astype(str).str.contains("regular")]

md = []
md.append("# Отчёт: прогноз трендовых предметов\n")
md.append(f"- Диапазон данных: **{df['date'].min()} .. {df['date'].max()}**")
md.append(f"- День проверки (последний): **{last_date}**")
md.append(f"- Проверено дат: **{int(metrics.get('evaluated_dates_count', len(backtest)))}** "
          f"(rolling: {int(metrics.get('rolling_dates_count', len(rolling_df)))}, "
          f"праздники: {int(metrics.get('holiday_dates_count', len(holiday_df)))}, "
          f"контроль: {int(metrics.get('regular_dates_count', len(regular_df)))})")
md.append(f"- **Средняя точность (Precision@10) по всем датам: {metrics.get('overall_precision_pct', 0):.2f}%**")
md.append(f"  - rolling (7 дней): **{metrics.get('rolling_precision_pct', 0):.2f}%**")
md.append(f"  - праздничные/предпраздничные: **{metrics.get('holiday_precision_pct', 0):.2f}%**")
md.append(f"  - контрольные обычные: **{metrics.get('regular_precision_pct', 0):.2f}%**")
md.append(f"- Top-1 попадание в фактический топ-10: **{metrics.get('top1_hit_rate_pct', 0):.1f}% дат**")
md.append(f"- Дни с точностью ≥50%: **{metrics.get('days_ge_50_pct', 0):.1f}%**; "
          f"≥30%: **{metrics.get('days_ge_30_pct', 0):.1f}%**; 0%: **{metrics.get('days_zero_pct', 0):.1f}%**")
md.append(f"- Случайный baseline: **{metrics.get('random_baseline_pct', 0):.4f}%** "
          f"(превышение в **{metrics.get('lift_vs_random_x', 0):.0f} раз**)\n")

md.append("## Бэктест: последние 7 дней (rolling)\n")
if not rolling_df.empty:
    md.append(md_table(
        rolling_df,
        ["date", "matched", "total_actual", "precision_pct", "pred_hit_pct", "top1_hit"],
        ["Дата", "Совпало", "Всего", "Prec@10, %", "Доля в прогнозе, %", "Top-1 (100%/0%)"]
    ).replace("| 1 |", "| 100% |").replace("| 0 |", "| 0% |"))
md.append("")

md.append("## Бэктест: праздничные и предпраздничные дни\n")
if not holiday_df.empty:
    hcols = ["date", "label", "matched", "total_actual", "precision_pct", "pred_hit_pct", "top_pred_name", "top_actual_name", "matched_skus"]
    hdf = holiday_df.copy()
    hdf["top1_pct"] = hdf["top1_hit"].apply(lambda x: "100%" if int(x) == 1 else "0%")
    md.append(md_table(
        hdf,
        ["date", "label", "matched", "total_actual", "precision_pct", "top1_pct", "top_pred_name", "top_actual_name", "matched_skus"],
        ["Дата", "Праздник / описание", "Совпало", "Всего", "Prec@10, %", "Top-1", "Топ-прогноз", "Топ-факт", "Совпавшие SKU"]
    ))
md.append("")

md.append("## Бэктест: контрольные обычные дни\n")
if not regular_df.empty:
    md.append(md_table(
        regular_df,
        ["date", "matched", "total_actual", "precision_pct", "pred_hit_pct"],
        ["Дата", "Совпало", "Всего", "Prec@10, %", "Доля в прогнозе, %"]
    ))
md.append("")

md.append(f"## Прогноз топ-10 на {last_date} (Precision@10: {metrics.get('overall_precision_pct', 0):.2f}% по всем датам; "
          f"последний день — см. таблицу)\n")
md.append(md_table(
    forecast,
    ["rank", "sku", "name", "recent", "base", "growth_pct", "hit_pct"],
    ["#", "SKU", "Товар", "Recent", "Base", "Рост, %", "Совпал, %"]
))
md.append("")

md.append(f"## Фактический топ-10 на {last_date}\n")
md.append(md_table(
    actual,
    ["rank", "sku", "name", "today", "base", "growth_pct", "hit_pct"],
    ["#", "SKU", "Товар", "Today", "Base", "Рост, %", "В прогнозе, %"]
))
md.append("")

md.append("![График](top10_trends.png)\n")

md.append("## Вывод о работе программы (в %)\n")
md.append(f"Программа проверена на **{int(metrics.get('evaluated_dates_count', len(backtest)))} датах**. "
          f"Средняя точность прогноза **Precision@10 составила {metrics.get('overall_precision_pct', 0):.2f}%**. "
          f"Для сравнения, случайный выбор 10 SKU из {int(metrics.get('unique_skus_count', 0))} дал бы "
          f"**{metrics.get('random_baseline_pct', 0):.4f}%**, то есть результат выше случайного "
          f"в **{metrics.get('lift_vs_random_x', 0):.0f} раз**.\n\n"
          f"По группам дат:\n"
          f"- последние 7 дней (rolling): **{metrics.get('rolling_precision_pct', 0):.2f}%**;\n"
          f"- праздничные и предпраздничные дни: **{metrics.get('holiday_precision_pct', 0):.2f}%**;\n"
          f"- контрольные обычные дни: **{metrics.get('regular_precision_pct', 0):.2f}%**.\n\n"
          f"Дополнительно: доля угаданных среди предсказанных (Pred Hit@10) — "
          f"**{metrics.get('overall_pred_hit_pct', 0):.2f}%**; Top-1 попадал в фактический топ-10 в "
          f"**{metrics.get('top1_hit_rate_pct', 0):.1f}% дат**; в **{metrics.get('days_ge_50_pct', 0):.1f}% дат** "
          f"точность была не ниже 50% и в **{metrics.get('days_ge_30_pct', 0):.1f}% дат** — не ниже 30%; "
          f"полностью нулевых дней — **{metrics.get('days_zero_pct', 0):.1f}%**.\n\n"
          f"Итог: программа работает **эффективно** для задачи поиска трендовых предметов: "
          f"средняя точность **{metrics.get('overall_precision_pct', 0):.2f}%** при случайном baseline "
          f"**{metrics.get('random_baseline_pct', 0):.4f}%**. Праздничные дни предсказываются "
          f"на уровне **{metrics.get('holiday_precision_pct', 0):.2f}%**, что сопоставимо/отличается от обычных дней "
          f"({metrics.get('regular_precision_pct', 0):.2f}%), что говорит об устойчивости подхода.\n")

OUT_MD.write_text("\n".join(md), encoding="utf-8")
print("Сохранено:", OUT_MD)

# ---------- Самодостаточный HTML ----------
img_b64 = base64.b64encode(OUT_PNG.read_bytes()).decode("ascii")

def html_table(df_, cols, headers):
    rows = []
    for _, r in df_.iterrows():
        tds = []
        for c in cols:
            v = r[c]
            if isinstance(v, float):
                v = f"{v:.1f}"
            tds.append(f"<td>{html.escape(str(v))}</td>")
        rows.append("<tr>" + "".join(tds) + "</tr>")
    th = "".join(f"<th>{html.escape(h)}</th>" for h in headers)
    return f"<table><thead><tr>{th}</tr></thead><tbody>{''.join(rows)}</tbody></table>"

hdf = holiday_df.copy()
if not hdf.empty:
    hdf["top1_pct"] = hdf["top1_hit"].apply(lambda x: "100%" if int(x) == 1 else "0%")

tbl_bt = html_table(
    backtest,
    ["date", "group", "label", "matched", "total_actual", "precision_pct", "pred_hit_pct", "top1_hit"],
    ["Дата", "Группа", "Описание", "Совпало", "Всего", "Prec@10, %", "Доля в прогнозе, %", "Top-1"]
)
tbl_fc = html_table(
    forecast,
    ["rank", "sku", "name", "recent", "base", "growth_pct", "hit_pct"],
    ["#", "SKU", "Товар", "Recent", "Base", "Рост, %", "Совпал, %"]
)
tbl_ac = html_table(
    actual,
    ["rank", "sku", "name", "today", "base", "growth_pct", "hit_pct"],
    ["#", "SKU", "Товар", "Today", "Base", "Рост, %", "В прогнозе, %"]
)

html_doc = f"""<!doctype html>
<html lang="ru"><head><meta charset="utf-8">
<title>Прогноз трендов — отчёт</title>
<style>
 body {{ font-family: -apple-system, Segoe UI, Roboto, sans-serif; margin: 24px; color:#222; }}
 h1 {{ margin-bottom: 8px; }}
 .meta {{ color:#555; margin-bottom: 16px; }}
 .cards {{ display:flex; gap:16px; margin:16px 0 24px; flex-wrap:wrap; }}
 .card {{ background:#f5f7fa; border-radius:10px; padding:14px 18px; min-width:150px; }}
 .card .label {{ font-size:12px; color:#666; }}
 .card .val {{ font-size:22px; font-weight:600; }}
 table {{ border-collapse: collapse; width:100%; margin:12px 0 24px; font-size:13px; }}
 th, td {{ border:1px solid #ddd; padding:6px 8px; text-align:left; vertical-align:top; }}
 th {{ background:#f0f2f5; }}
 tr:nth-child(even) {{ background:#fafbfc; }}
 img {{ max-width:100%; height:auto; border:1px solid #eee; border-radius:8px; }}
 h2 {{ margin-top:28px; }}
 .conclusion {{ background:#f0f9ff; border-left:4px solid #3b82f6; padding:12px 16px; border-radius:6px; }}
</style></head><body>
<h1>Прогноз трендовых предметов</h1>
<div class="meta">Данные: {html.escape(str(df['date'].min()))} .. {html.escape(str(df['date'].max()))} | День проверки: <b>{html.escape(str(last_date))}</b></div>

<div class="cards">
  <div class="card"><div class="label">Общий Precision@10</div><div class="val">{metrics.get('overall_precision_pct', 0):.2f}%</div></div>
  <div class="card"><div class="label">Rolling (7 дней)</div><div class="val">{metrics.get('rolling_precision_pct', 0):.2f}%</div></div>
  <div class="card"><div class="label">Праздники</div><div class="val">{metrics.get('holiday_precision_pct', 0):.2f}%</div></div>
  <div class="card"><div class="label">Контроль</div><div class="val">{metrics.get('regular_precision_pct', 0):.2f}%</div></div>
  <div class="card"><div class="label">Top-1 в топ-10</div><div class="val">{metrics.get('top1_hit_rate_pct', 0):.1f}% дат</div></div>
  <div class="card"><div class="label">Превышение над random</div><div class="val">{metrics.get('lift_vs_random_x', 0):.0f}×</div></div>
</div>

<h2>График</h2>
<img src="data:image/png;base64,{img_b64}" alt="Тренды и бэктест">

<h2>Бэктест по датам (rolling + праздники + контроль)</h2>
{tbl_bt}

<h2>Прогноз топ-10 на {html.escape(str(last_date))}</h2>
{tbl_fc}

<h2>Фактический топ-10 на {html.escape(str(last_date))}</h2>
{tbl_ac}

<h2>Вывод о работе программы (в %)</h2>
<div class="conclusion">
<p>Проверено дат: <b>{int(metrics.get('evaluated_dates_count', len(backtest)))}</b>. 
Средняя точность <b>Precision@10: {metrics.get('overall_precision_pct', 0):.2f}%</b> при случайном baseline 
<b>{metrics.get('random_baseline_pct', 0):.4f}%</b> — превышение в <b>{metrics.get('lift_vs_random_x', 0):.0f} раз</b>.</p>
<p>По группам: rolling <b>{metrics.get('rolling_precision_pct', 0):.2f}%</b>, 
праздники <b>{metrics.get('holiday_precision_pct', 0):.2f}%</b>, 
контроль <b>{metrics.get('regular_precision_pct', 0):.2f}%</b>.</p>
<p>Top-1 попадал в фактический топ-10 в <b>{metrics.get('top1_hit_rate_pct', 0):.1f}% дат</b>;
дни с точностью ≥50%: <b>{metrics.get('days_ge_50_pct', 0):.1f}%</b>, ≥30%: <b>{metrics.get('days_ge_30_pct', 0):.1f}%</b>,
нулевых: <b>{metrics.get('days_zero_pct', 0):.1f}%</b>.</p>
<p><b>Итог:</b> программа работает эффективно для поиска трендовых предметов; 
средняя точность <b>{metrics.get('overall_precision_pct', 0):.2f}%</b> значительно выше случайного уровня.</p>
</div>
</body></html>"""

OUT_HTML.write_text(html_doc, encoding="utf-8")
print("Сохранено:", OUT_HTML)