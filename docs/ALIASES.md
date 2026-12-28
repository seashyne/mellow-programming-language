# MellowLang Alias Reference (v3.7.0)

คู่มือรวม **alias ทั้งหมดที่ compiler และ runtime รองรับจริง** ใน MellowLang โดยแยกชัดเจนระหว่าง:

- **Canonical Standard (Clean `end` Edition)** — มาตรฐานเดียวที่แนะนำให้ใช้ทั้งโปรเจกต์ (ผ่าน `mellow check --strict`)
- **Compatibility Alias** — คำสำรองที่ `mellow run` ยังรันได้ 100% เพื่อไม่ให้โค้ดเก่าพัง
- **Auto-Upgrade (`mellow fmt --write`)** — รายการที่ตัวจัดรูปแบบแปลงให้เป็น Canonical อัตโนมัติได้ทันที

```bash
mellow check --strict file.mellow   # ตรวจหา legacy alias พร้อมคำแนะนำบรรทัดต่อบรรทัด
mellow fmt --write file.mellow      # แปลง alias และโครงสร้างบล็อกเก่าเป็น Clean `end`
```

---

## 1. Keyword และโครงสร้างภาษา (Syntax Aliases)

| หมวด | Canonical (ใช้ตัวนี้เป็นหลัก) | Alias ที่ยังรันได้ใน `mellow run` | `check --strict` | `fmt --write` แปลงให้อัตโนมัติ |
| --- | --- | --- | --- | --- |
| ตัวแปร (เปลี่ยนค่าได้) | `let x = 10` | `local`, `var`, `keep` | แจ้งเตือน | ✅ → `let` |
| ค่าคงที่ | `const MAX = 100` | *(ใช้ `const` ตัวเดียว)* | ผ่าน | คงเดิม |
| ฟังก์ชัน | `function add(a, b)` *(ตัวย่อ `fn` ใช้ผ่าน `--strict` ได้)* | `def`, `skill` | แจ้งเตือน | ✅ → `function` (`fn` คงเป็นตัวย่อ) |
| ฟังก์ชัน export (C ABI) | `export function add(a, b)` *(ตัวย่อ `export fn`)* | `export def` | แจ้งเตือน | ✅ → `export function` |
| Lambda (inline) | `fn(x): x * 2` | `lambda x: x * 2`, `skill(x): x * 2` | แจ้งเตือน (`lambda`) | คงเดิม |
| เงื่อนไข | `if`, `elif`, `else` | `check`, `also`, `elseif` | แจ้งเตือน | ✅ → `if` / `elif` |
| จบเงื่อนไข / ลูป | หัวบล็อกเปล่า + `end` | `:` + indent, `then`, `do` | แจ้งเตือน | ✅ ตัด `:`, `then`, `do` และเติม `end` |
| ลูป | `for i in 0..n` / `0..=n`, `while cond` | `for i = a, b[, step] do`, `repeat` / `until`, `loop` | แจ้งเตือน | ตัด `do` / `:` |
| Error | `raise "msg"` | `throw "msg"` | แจ้งเตือน | ✅ → `raise` |
| แสดงผล | `print(x)` | `show x`, `println(x)` | แจ้งเตือน (`show`) | ✅ `show` → `print(...)` |
| เพิ่มสมาชิก list | `xs.push(v)` หรือ `list.push(xs, v)` | `put v into xs` | แจ้งเตือน (`put ... into`) | คงเดิม |
| Comment | `# comment` | `-- comment`, `// comment` | แจ้งเตือน | ✅ → `#` |
| ค่าว่าง | `none` | `nil`, `null` | แจ้งเตือน | ✅ → `none` |
| ไม่เท่ากัน | `!=` | `~=` | แจ้งเตือน | ✅ → `!=` |
| Import module | `import mod as m` | `use mod as m`, `need mod as m` | ผ่าน | คงเดิม |
| เรียก module builtin | `math.sqrt(x)` | `get math.sqrt(x)`, `call math.sqrt(x)` | ผ่าน | คงเดิม |

> **หมายเหตุ**: `end` ใน MellowLang เป็นมาตรฐานหลักของบล็อก (Clean `end` Edition) ส่วน `mellow fmt --write` จะแปลงไฟล์สไตล์ Python (`:` + indent) ให้เติม `end` อัตโนมัติได้ทันที

---

## 2. Type Annotation Aliases (`mellowc_typecheck.inc`)

ตอนระบุชนิดข้อมูลแบบ optional (เช่น `let x: int = 10` หรือ `fn f(s: str) -> float`) compiler ปรับชื่อ alias เหล่านี้เป็นชื่อมาตรฐานเดียวกัน:

| Canonical Type | Alias ที่ยอมรับ |
| --- | --- |
| `int` | `i64`, `i32`, `int64` |
| `float` | `f64`, `f32`, `double` |
| `str` | `string` |
| `bool` | `boolean` |
| `none` | `null`, `nil`, `void` |
| `any` | *(ปิดการตรวจ mismatch เฉพาะจุด)* |
| `list`, `map`, `<StructName>` | *(ใช้ชื่อตรงตัว)* |

---

## 3. Built-in Function & Module Aliases (`mellowc_modules.c`)

### I/O, ระบบ และแปลงชนิดข้อมูล
| การทำงาน | ชื่อสั้น / ยอดนิยม | Module Alias ที่เรียกได้เหมือนกัน |
| --- | --- | --- |
| แสดงผล | `print`, `println` | `io.print`, `io.println` |
| เขียนข้อความ | `write` | `io.write` |
| รับอินพุต | `input`, `readline`, `read_line`, `ask` | `io.input`, `io.readline`, `io.read_line`, `io.ask` |
| แปลงชนิดข้อมูล (v3.7.0) | `int(x)`, `float(x)`, `str(x)` | `type.to_int(x)`, `type.to_float(x)`, `type.to_str(x)` |
| Args / Env / CWD / Sleep / Exit | `args`, `argv`, `getenv`, `cwd`, `sleep_ms`, `exit` | `sys.args`, `sys.argv`, `sys.getenv`, `sys.cwd`, `sys.sleep_ms`, `sys.exit` |
| เวลา | `clock_ms` | `time.clock_ms` |
| Garbage Collector | `gc_collect`, `gc_stats` | `gc.collect`, `gc.stats` |
| Concurrency | `spawn`, `yield`, `workers`, `worker_count`, `scheduler_mode` | `thread.*` |
| Channel | `channel`, `send`, `recv` | `chan.*` |

### คณิตศาสตร์และ Domain Modules
| กลุ่ม | รูปแบบสั้น (`_`) | รูปแบบ module (`.`) |
| --- | --- | --- |
| Math | `abs`, `floor`, `ceil`, `sqrt`, `min`, `max`, `clamp`, `lerp` | `math.abs`, `math.floor`, `math.ceil`, `math.sqrt`, `math.min`, `math.max`, `math.clamp`, `math.lerp` |
| Vector | `math.vec`, `math.vector` | *(ชี้ syscall `286` เดียวกัน)* |
| Random | `random` | `random.range` |
| Canvas | `canvas_create`, `canvas_clear`, `canvas_pixel`, `canvas_line`, `canvas_rect`, `canvas_circle`, `canvas_save` | `canvas.*` |
| Money | `money`, `money_of`, `money_add`, `money_sub`, `money_mul`, `money_div`, `money_quantize`, `money_format`, `money_amount`, `money_currency`, `money_eq`, `money_lt`, `money_gt` | `money.of`, `money.add`, `money.sub`, ... |
| Ledger | `ledger_create`, `ledger_post`, `ledger_verify`, `ledger_balance`, `ledger_entries` | `ledger.*` |
| Storage | `storage_dir`, `storage_pwd`, `storage_info`, `save_data`, `load_data`, `mkdir` | `storage.dir`, `storage.pwd`, `storage.info`, `storage.save`, `storage.load`, `storage.mkdir` |
| Filesystem | `fs_read`, `fs_write`, `fs_append`, `fs_exists`, `fs_delete`, `fs_mkdir`, `fs_pwd`, `file_read`, `file_write`, `file_append`, `file_exists`, `file_delete` | `fs.*`, `file.*` |
| Server | `server_request`, `server_json`, `server_text`, `server_status` | `server.*` |
| Data | `data_open_jsonl`, `data_open_csv`, `data_next`, `data_close`, `data_cancel`, `data_info`, `data_project`, `data_where`, `data_sum`, `data_sqlite_*` | `data.*` |
| FFI | `ffi_load` / `ffi_open`, `ffi_bind`, `ffi_call` / `ffi_invoke`, `ffi_close` / `ffi_free`, `ffi_error`, `ffi_call_symbol` | `ffi.load` / `ffi.open`, `ffi.bind`, `ffi.call` / `ffi.invoke`, `ffi.close` / `ffi.free`, `ffi.error` / `ffi.last_error`, `ffi.call_symbol` |
| Game / AI | `game.ease_*`, `game.tween`, `game.neighbors4/8`, `game.astar`, `ai.seek/flee/arrive/wander/patrol`, `ai.in_range/in_sight/nearest/filter_range` | `game.easing.*`, `game.tween.step`, `game.grid.*`, `game.path.astar`, `ai.steering.*`, `ai.perception.*` |

---

## 4. Method Aliases บน `list`, `str`, `map` (`mellowc_methods.inc`)

ตั้งแต่ v3.6.0 สามารถเรียกใช้ในรูปแบบ method chaining แทน `string.*` / `list.*` ได้:

| Method Form | เทียบเท่า Module Call | หมายเหตุ |
| --- | --- | --- |
| `xs.len()` / `s.len()` / `m.len()` | `len(x)` | ใช้ได้กับ `list`, `str`, `map` |
| `s.trim().upper()` | `string.upper(string.trim(s))` | รองรับ `lower`, `upper`, `trim`, `replace`, `split`, `join`, `starts_with`, `ends_with`, `repeat`, `pad_left`, `pad_right`, `format` |
| `s.contains(sub)` / `s.find(sub)` | `string.contains(s, sub)` / `string.find(s, sub)` | แยกตามชนิด receiver (`str` vs `list`) |
| `xs.contains(v)` / `xs.has(v)` / `xs.find(v)` | `list.has(xs, v)` / `list.find(xs, v)` | ใช้ได้กับ `list` |
| `xs.push(v)`, `xs.insert(i, v)`, `xs.remove(v)`, `xs.sort()`, `xs.reverse()`, `xs.set(i, v)` | `xs = list.<op>(xs, ...)` | ในบรรทัดคำสั่งจะอัปเดต `xs` ให้ทันที (reject ถ้า `xs` เป็น `const`) |
| `xs.sorted()`, `xs.reversed()`, `xs.pop()`, `xs.count(v)`, `xs.any()`, `xs.all()` | `list.<op>(xs, ...)` | คืนค่าใหม่โดยไม่แก้ `xs` เดิม |

---

## 5. แนวทางใช้งานแนะนำ
- **โหมดมนุษย์ (เก็บใน Git)**: ใช้ชุด **Canonical Clean `end`** (`let`, `const`, `function` / ตัวย่อ `fn`, `#`, `none`, `!=`, `print()`, `xs.push()`, `end`) และรัน `mellow check --strict` ใน CI
- **โหมด AI (`.mai` / `@mai1`)**: ดูคู่มือ [`AI_SYNTAX.md`](AI_SYNTAX.md) ใช้ `mellow fmt --to-ai` / `mellow fmt --to-human` แปลงไป-กลับได้ 100%
- **ย้ายโค้ดเก่า**: รัน `mellow fmt --write old_script.mellow` แล้วเช็กซ้ำด้วย `mellow check --strict old_script.mellow`
