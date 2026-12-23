import duckdb
con = duckdb.connect()

print(con.execute("""
    DESCRIBE SELECT *
    FROM read_parquet(
        'D:/data/user_actions_3_months/date=2024-03-01/action_type=search/*.parquet',
        hive_partitioning=1
    )
""").fetchdf())

print(con.execute("""
    SELECT *
    FROM read_parquet(
        'D:/data/user_actions_3_months/date=2024-03-01/action_type=search/*.parquet',
        hive_partitioning=1
    )
    LIMIT 5
""").fetchdf())