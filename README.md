# Поиск по MS MARCO

Булев поиск и BM25 по 10 960 555 документам [MS MARCO V2.1](https://trec-rag.github.io/annoucements/2025-rag25-corpus/). Для Linux и macOS нужны C++17, `make` и zlib, для оценки — Python 3.9+.

## Скачать и собрать

```sh
git clone https://github.com/DenisSarah/information-retrieval.git
cd information-retrieval
make
make -C hw02
```

Скачайте корпус и постройте оба индекса один раз. Если индексы уже есть, переходите к запуску.

```sh
mkdir -p data/msmarco
curl -fL -C - -o data/msmarco_v2.1_doc.tar https://msmarco.z22.web.core.windows.net/msmarcoranking/msmarco_v2.1_doc.tar
tar -xf data/msmarco_v2.1_doc.tar -C data/msmarco
./build/search index data/msmarco build/msmarco.idx 256
./build/hw02 build build/msmarco.idx build/l1
```

## Запуск

| | Пример запроса в терминале | Веб-поиск |
|---|---|---|
| ДЗ №1 · булев поиск | `./build/search search build/msmarco.idx 'dijkstra AND NOT algorithm' 3` | `make web` → [порт 8000](http://127.0.0.1:8000/) |
| ДЗ №2 · BM25 с близостью слов | `./build/hw02 search build/l1 'dijkstra algorithm' 3` | `make -C hw02 web` → [порт 8001](http://127.0.0.1:8001/) |

Тесты — `make test`. Остановка веб-сервера — `Ctrl+C`.

## Сжатие ДЗ №2

Списки разбиты на независимые блоки до 128 документов. Номера документов и позиции кодируются разностями с битовой упаковкой или VarInt.

| Позиционные списки | Размер, ГиБ | Сжатие |
|---|---:|---:|
| Без сжатия (`uint32`) | 101,43 | 1,00× |
| VarInt (L1v4) | 33,52 | 3,03× |
| Блоки (L1v5) | 29,95 | **3,39×** |

Весь индекс L1v5 со словарём и метаданными занимает **32,37 ГиБ**. Измерить — `./build/hw02 stats build/l1`.

## Оценка качества

Запуск — `python3 hw02/evaluate.py`. Скрипт скачивает запросы и разметку TREC. Параметры подобраны по nDCG@10 на DL 2021 (57 запросов). Результаты ниже — на DL 2023 (82 запроса). В nDCG используется выигрыш `2^rel − 1`.

| Ранжирование | k1 | b | Вес близости | nDCG@10 | Recall@100 |
|---|---:|---:|---:|---:|---:|
| Исходный BM25 | 1,2 | 0,75 | 0 | 0,2937 | 0,2778 |
| BM25 после подбора | 1,8 | 0,5 | 0 | 0,3218 | 0,2785 |
| BM25 с близостью слов | 1,8 | 0,5 | 0,5 | **0,3347** | **0,2871** |
