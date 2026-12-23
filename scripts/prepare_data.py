import duckdb
from pathlib import Path

ROOT = Path("/mnt/d/data/user_actions_3_months")
OUT  = Path("/mnt/d/data/agg_items.csv")
PROD_OUT = Path("/mnt/d/data/product_information.csv")

con = duckdb.connect()

glob_all = str(ROOT / "*" / "*" / "*.parquet")
print("Читаю:", glob_all)

# 1. Смотрим колонки
cols = [r[0] for r in con.execute(
    f"DESCRIBE SELECT * FROM read_parquet('{glob_all}', hive_partitioning=1)"
).fetchall()]
print("Колонки в parquet:", cols)

sku_candidates = ["sku", "item_id", "product_id", "sku_id", "item"]
sku_col = next((c for c in cols if c.lower() in sku_candidates), None)
if not sku_col:
    raise RuntimeError("Не найдена колонка SKU. Добавьте её имя в sku_candidates.")
print("Колонка SKU:", sku_col)

# 2. Агрегация предметов по дням
# Веса: просмотр=1, клик=2, избранное=3, корзина=5
con.execute(f"""
    COPY (
        SELECT
            CAST("{sku_col}" AS VARCHAR) AS sku,
            CAST(date AS VARCHAR)        AS date,
            SUM(CASE action_type
                    WHEN 'view'     THEN 1
                    WHEN 'click'    THEN 2
                    WHEN 'favorite' THEN 3
                    WHEN 'to_cart'  THEN 5
                    ELSE 0
                END) AS count
        FROM read_parquet('{glob_all}', hive_partitioning=1)
        WHERE action_type IN ('view','click','favorite','to_cart')
          AND "{sku_col}" IS NOT NULL
        GROUP BY 1, 2
    )
    TO '{OUT.as_posix()}' (HEADER, DELIMITER ',')
""")
print("Готово:", OUT)

# 3. Опционально: справочник товаров -> product_information.csv
prod_parquet = Path("/mnt/d/data/product_information")
if prod_parquet.exists():
    pq = list(prod_parquet.rglob("*.parquet"))
    if pq:
        pcols = [r[0] for r in con.execute(
            f"DESCRIBE SELECT * FROM read_parquet('{prod_parquet.as_posix()}/**/*.parquet')"
        ).fetchall()]
        psku = next((c for c in pcols if c.lower() in sku_candidates), None)
        pname = next((c for c in pcols if c.lower() in ("name","title","product_name")), None)
        if psku and pname:
            con.execute(f"""
                COPY (
                    SELECT CAST("{psku}" AS VARCHAR) AS sku,
                           CAST("{pname}" AS VARCHAR) AS name
                    FROM read_parquet('{prod_parquet.as_posix()}/**/*.parquet')
                )
                TO '{PROD_OUT.as_posix()}' (HEADER, DELIMITER ',')
            """)
            print("Готово:", PROD_OUT)