#!/usr/bin/env bash
set -euo pipefail

mkdir -p data

echo "[1/2] Распаковка user_actions.tar.gz ..."
tar -xzf user_actions.tar.gz -C data/

echo "[2/2] Распаковка product_information.tar.gz ..."
tar -xzf product_information.tar.gz -C data/

echo "Готово. Файлы в data/:"
ls -lh data/