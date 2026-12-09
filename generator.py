import csv
import random
from datetime import datetime, timedelta
header = ['user_client_id', 'timestamp', 'action_family', 'action_type', 'search_query', 'sku']
rows = []

start_date = datetime(2024, 3, 1)
for day in range(14):
    current_date = start_date + timedelta(days=day)
    date_str = current_date.strftime('%Y-%m-%d')
    for _ in range(100):
        rows.append([random.randint(1000, 9999), f"{date_str} 10:00:00", "search", "open", "молоко", ""])
    for _ in range(80):
        rows.append([random.randint(1000, 9999), f"{date_str} 11:00:00", "search", "open", "хлеб", ""])
    count_protein = 5 + day * 10 
    for _ in range(count_protein):
        rows.append([random.randint(1000, 9999), f"{date_str} 12:00:00", "search", "open", "протеин", ""])
    count_tulips = 2 if day < 5 else day * 15
    for _ in range(count_tulips):
        rows.append([random.randint(1000, 9999), f"{date_str} 13:00:00", "search", "open", "тюльпаны", ""])
    if random.random() > 0.5:
        rows.append([random.randint(1000, 9999), f"{date_str} 14:00:00", "search", "open", "экзотический фрукт", ""])
    rows.append([random.randint(1000, 9999), f"{date_str} 15:00:00", "banner", "click", "", ""])
with open('events.csv', 'w', newline='', encoding='utf-8') as f:
    writer = csv.writer(f)
    writer.writerow(header)
    writer.writerows(rows)
print("Файл events.csv успешно создан!")