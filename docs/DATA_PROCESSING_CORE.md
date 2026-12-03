# Data Processing Core

Mellow v2.8.0 processes large files as bounded batches instead of loading an
entire dataset into one list.

## Runtime model

- JSONL and CSV streams are opened as opaque handles.
- `data_next(handle)` returns at most the configured batch size.
- Empty batches signal end-of-stream.
- `data_cancel` and `data_close` release resources.
- `--max-ms` is checked while reading records and executing data operations.
- Every run uses the same bounded data manager and cleanup rules.
- `data.where`, `data.project`, and `data.sum` execute directly in native C without a host callback.

## Recommended command

```bash
mellow run job.mellow --data-max-rows 5000
```

SQLite writes are disabled unless explicitly enabled:

```bash
mellow run import.mellow --data-write
```

## Benchmark

```bash
python benchmarks/data_core_benchmark.py --rows 10000
python benchmarks/data_core_benchmark.py --rows 100000
python benchmarks/data_core_benchmark.py --rows 1000000
python benchmarks/native_data_transform_benchmark.py --rows 1000 --rounds 250 --repeats 7
```

The benchmark reports elapsed time and rows per second. Performance depends on
storage, Python version, record width, and transformation complexity.

Measured 2026-11-05 on commit `13b67178` (Windows 11, Intel64): the C engine
sustained 8.2-8.9 million rows/second on a where+project+sum workload. The
comparison engine used at the time was removed in 3.1.0 and the benchmark script
went with it, so these numbers are historical; re-measure before quoting them.
The benchmark measured in-memory transforms, not JSONL/CSV disk parsing.

## Boundaries

This core is intended for business rules, ETL-style scripts, validation, and
batch orchestration. Databases and analytical engines should remain responsible
for storage, indexing, joins, parallel scans, and distributed execution.
