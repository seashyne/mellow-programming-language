# คู่มือการใช้งานภาษา Mellow (MellowLang User Guide)

เวอร์ชัน: **3.1.0**  
สถาปัตยกรรมหลัก: **Full Native C Standalone Engine**

Mellow เป็นภาษา Sandbox Scripting ที่ออกแบบมาสำหรับการพัฒนาเกม, เครื่องมือ (tools), ระบบกฎธุรกิจ/การเงินที่ต้องการความแน่นอน (deterministic business rules) และการทดลองพฤติกรรม AI

---

## สารบัญ (Table of Contents)

1. [การติดตั้งและเริ่มต้นใช้งาน (Quick Start)](#1-การติดตั้งและเริ่มต้นใช้งาน-quick-start)
2. [คำสั่ง CLI พื้นฐาน (CLI Commands)](#2-คำสั่ง-cli-พื้นฐาน-cli-commands)
3. [ไวยากรณ์พื้นฐาน (Language Basics)](#3-ไวยากรณ์พื้นฐาน-language-basics)
4. [การควบคุมการทำงาน (Control Flow)](#4-การควบคุมการทำงาน-control-flow)
5. [ฟังก์ชัน (Functions)](#5-ฟังก์ชัน-functions)
6. [โครงสร้างข้อมูล (Collections: Lists & Maps)](#6-โครงสร้างข้อมูล-collections-lists--maps)
7. [ไลบรารีมาตรฐาน (Standard Libraries & Modules)](#7-ไลบรารีมาตรฐาน-standard-libraries--modules)
8. [ความปลอดภัยและการเงิน (Money & Ledger Core)](#8-ความปลอดภัยและการเงิน-money--ledger-core)
9. [การประมวลผลข้อมูล (Data Processing & SQLite)](#9-การประมวลผลข้อมูล-data-processing--sqlite)
10. [ระบบ Concurrency (Tasks & Channels)](#10-ระบบ-concurrency-tasks--channels)
11. [ระบบจัดการแพ็กเกจ (Package Management)](#11-ระบบจัดการแพ็กเกจ-package-management)
12. [Mellow Native (AOT/JIT Build, FFI, Export)](#12-mellow-native-build-ffi-export)
13. [ตัวอย่างโปรแกรมสมบูรณ์ (Complete Tour)](#13-ตัวอย่างโปรแกรมสมบูรณ์-complete-tour)

---

## 1. การติดตั้งและเริ่มต้นใช้งาน (Quick Start)

Mellow มี Runtime หลักเป็น **Standalone C Binary** ทำงานได้รวดเร็วทันทีโดย **ไม่ต้องติดตั้ง Python หรือ C Compiler เพิ่มเติมบนเครื่อง**:

### บน Windows:
```powershell
# ติดตั้งไบนารี Native
.\scripts\install-native.ps1

# ตรวจสอบสถานะการติดตั้ง
mellow doctor

# ทดสอบรันตัวอย่างแรก
mellow run examples\hello.mellow
```

### บน Linux / macOS:
```bash
sh scripts/install-native.sh --add-path
export PATH="$HOME/.local/bin:$PATH"
mellow doctor
mellow run examples/hello.mellow
```

---

## 2. คำสั่ง CLI พื้นฐาน (CLI Commands)

ตัวรัน `mellow` รองรับคำสั่งมาตรฐานในตัว:

```bash
# รันโปรแกรม .mellow
mellow run app.mellow

# ตรวจสอบไวยากรณ์และคอมไพล์โดยไม่รัน
mellow check app.mellow

# ตรวจสอบสภาพแวดล้อมและความพร้อมของ Runtime
mellow doctor

# ดูเวอร์ชันและข้อมูลระบบ
mellow --version
mellow --runtime-info

# แสดงคำสั่งช่วยเหลือทั้งหมด
mellow help
```

---

## 3. ไวยากรณ์พื้นฐาน (Language Basics)

### 3.1 รูปแบบไฟล์และการย่อหน้า (Indentation)
ไฟล์ Mellow ใช้นามสกุล `.mellow` และใช้การย่อหน้า (แนะนำ **4 spaces**) ในการแบ่งบล็อกคำสั่ง:

```mellow
let message = "Hello, Mellow!"
print(message)
```

### 3.2 คอมเมนต์ (Comments)
ใช้เครื่องหมาย `#` หรือ `//`:
```mellow
# นี่คือคอมเมนต์แบบเต็มบรรทัด
let score = 100  # คอมเมนต์ต่อท้ายคำสั่ง
// คอมเมนต์แบบ C-style ก็รองรับเช่นกัน
```

### 3.3 การประกาศตัวแปร (Variables)
ใช้คีย์เวิร์ด `let` หรือกำหนดค่าตัวแปรโดยตรง:
```mellow
let name = "Mellow"
let score = 0

# กำหนดค่าใหม่
score = score + 10

# กำหนดค่าหลายตัวแปรพร้อมกัน
let x, y = 10, 20
```

ตั้งแต่ v3.1.0 เขียน type annotation แบบ optional ได้ (native engine เท่านั้น):

```mellow
let name: str = "Mellow"
let score: int = 0
let ratio: float = 0.75
```

ถ้าไม่ใส่ type ภาษายังเป็น dynamic เหมือนเดิม — annotation เป็นเอกสารประกอบ
และช่วยให้ Cranelift backend infer ชนิดได้แม่นขึ้น

### 3.4 ชนิดข้อมูลพื้นฐาน (Data Types)
* **Number:** จำนวนเต็ม (`int64`) และทศนิยม (`float64`) เช่น `42`, `-7`, `3.14`
* **String:** ข้อความในเครื่องหมาย `"..."` หรือ `'...'`
* **Boolean:** `true` หรือ `false`
* **None/Null:** ค่าว่าง แทนด้วย `none` หรือ `null`

```mellow
let count = 42
let ratio = 0.75
let active = true
let empty = none

# ตรวจสอบชนิดข้อมูลด้วย type()
print(type(count))  # แสดง: i64
print(type(ratio))  # แสดง: f64
```

### 3.5 การแสดงผลและรับค่า (I/O)
```mellow
# แสดงผลพร้อมขึ้นบรรทัดใหม่
print("Hello", "World")
println("Line 2")

# แสดงผลโดยไม่ขึ้นบรรทัดใหม่
write("Enter name: ")

# รับข้อความจากผู้ใช้
let user = input("Name: ")
```

---

## 4. การควบคุมการทำงาน (Control Flow)

### 4.1 เงื่อนไข (If - Elif - Else)
```mellow
let score = 75

if score >= 80:
    print("Grade A")
elif score >= 70:
    print("Grade B")
elif score >= 50:
    print("Pass")
else:
    print("Try again")
```

### 4.2 ลูปแบบช่วงตัวเลข (For-in-Range)
รูปแบบ: `for <var> in range(<start>, <stop>):` (ไม่รวมค่า stop):
```mellow
for i in range(0, 5):
    if i == 1:
        continue   # ข้ามรอบนี้
    if i == 4:
        break      # ออกจากลูปทันที
    print("i =", i)
```

### 4.3 ลูปเงื่อนไข (While Loop)
```mellow
let count = 0
while count < 3:
    print("count:", count)
    count = count + 1
```

### 4.4 จัดการข้อผิดพลาด (try / catch / finally)
```mellow
try:
    let value = 10 / 0
catch err:
    print("เกิดข้อผิดพลาด:", err)
finally:
    print("ทำความสะอาดเสร็จ")
```

- `catch err:` รับข้อความที่อ่านได้ เช่น `division by zero`
- `catch:` แบบไม่ตั้งชื่อก็ได้ (ใช้ชื่อ `err` ให้อัตโนมัติ)
- ใช้ `try + finally` โดยไม่มี `catch` เพื่อให้ cleanup รันแล้วส่ง error ต่อ
- `finally` รันทั้งตอนจบปกติ ตอน error และตอน `return` ออกจาก `try`
- ใน native runtime ยังห้าม `break`/`continue` กระโดดข้าม `finally`
  (compile error) — ให้ย้ายออกนอก `try` หรือใช้ flag แล้วตรวจทีหลัง

> ใช้ได้กับ `bin/mellow` (native) เท่านั้น — Python IR engine ยังไม่รองรับ

---

## 5. ฟังก์ชัน (Functions)

ประกาศฟังก์ชันด้วยคีย์เวิร์ด `def` และคืนค่าด้วย `return`:

```mellow
# ฟังก์ชันทั่วไป
def add(a, b):
    return a + b

# ฟังก์ชันแบบมี Default Parameter
def greet(who, greeting="Hello"):
    return greeting + ", " + who + "!"

print(add(10, 20))         # 30
print(greet("Mali"))       # Hello, Mali!
print(greet("Mali", "Hi")) # Hi, Mali!
```

### ฟังก์ชันแบบเรียกตัวเองซ้ำ (Recursion)
```mellow
def fib(n):
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)

print("fib(20) =", fib(20))  # 6765
```

---

## 6. โครงสร้างข้อมูล (Collections: Lists & Maps)

> **ข้อควรรู้สำคัญ:** ใน Full Native C Runtime ของ Mellow ตัว List และ Map เป็น **Value Types** ฟังก์ชันช่วยแก้ไขจะคืนค่าเป็น Collection ก้อนใหม่เสมอ ทำให้โค้ดปลอดภัยและคาดเดาผลได้ง่าย (Deterministic)

### 6.1 รายการข้อมูล (Lists)
```mellow
let items = [10, 20, 30]

# อ่านค่าตาม Index (index ติดลบหมายถึงนับจากท้าย)
print(items[0])    # 10
print(items[-1])   # 30
print(len(items))  # 3

# เพิ่มข้อมูลด้วย list.push()
items = list.push(items, 40)
print(items)  # [10, 20, 30, 40]

# เขียนทับสมาชิกด้วย index (v3.1.0, native engine)
items[0] = 99
print(items)  # [99, 20, 30, 40]

# วนลูปอ่านข้อมูลใน List
let count = len(items)
for i in range(0, count):
    print("index", i, "=", items[i])
```

### 6.2 ตารางจับคู่ข้อมูล (Maps / Dictionaries)
```mellow
let player = {
    "name": "Mali",
    "hp": 100
}

# อ่านค่าตาม Key
print(player["name"])

# กำหนดค่าใหม่ด้วย map.set()
player = map.set(player, "mp", 50)

# อ่านค่าแบบมี Default Value ป้องกันข้อผิดพลาด
let shield = map.get(player, "shield", 0)

# ดูรายชื่อ Keys ทั้งหมด
print(map.keys(player))  # [name, hp, mp]
```

---

## 7. ไลบรารีมาตรฐาน (Standard Libraries & Modules)

Mellow มาพร้อม Built-in Modules ที่ทำงานแบบ Native ในตัว:

```mellow
# โมดูลข้อความ
print(string.upper("mellow"))       # MELLOW
print(string.split("a,b,c", ","))    # [a, b, c]

# โมดูลคณิตศาสตร์
import math as m
print(m.sqrt(81))    # 9
print(m.floor(3.8))   # 3

# โมดูลเวลา
print("Current ms:", time.ms())

# โมดูลระบบ
print("Current dir:", cwd())
let args_list = args()
```

---

## 8. ความปลอดภัยและการเงิน (Money & Ledger Core)

ห้ามใช้ตัวเลข float ทั่วไปคำนวณเงินเพราะอาจเกิดความคลาดเคลื่อน Mellow จึงมีระบบคำนวณเงินและบัญชีระดับ Native:

### 8.1 การคำนวณเงินที่แม่นยำ (Exact Decimal Money)
```mellow
let price = money("199.99", "THB")
let fee = money("15.50", "THB")
let total = money_add(price, fee)

print(money_format(total))   # THB 215.49
print(money_amount(total))   # 215.49
print(money_currency(total)) # THB
```

### 8.2 สมุดบัญชีความปลอดภัยสูง (Immutable Ledger Core)
บันทึกรายการบัญชีแบบ Double-Entry ตรวจสอบความถูกต้องด้วย Hash-Chain อัตโนมัติ:

```mellow
let book = ledger_create("THB")

# ลงบันทึกรายการขาย (ผลรวมต้องได้ 0.00 เสมอ)
let rows = [
    {"account": "cash", "amount": "100.00"},
    {"account": "revenue", "amount": "-100.00"}
]
let updated_book = ledger_post(book, "txn-001", rows, "cash sale")

# ตรวจสอบยอดคงเหลือและความสมบูรณ์ของบัญชี
let balance = ledger_balance(updated_book, "cash")
let audit = ledger_verify(updated_book)

print(money_format(balance))  # THB 100.00
print("Audit passed:", audit["ok"])  # true
```

### 8.3 การรันในโหมด Finance Sandbox
```powershell
mellow run finance_rules.mellow --sandbox=finance
```
*โหมดนี้จะปิดกั้นการเข้าถึง I/O, ไฟล์ภายนอก, และ Network เพื่อความปลอดภัยสูงสุด*

---

## 9. การประมวลผลข้อมูล (Data Processing & SQLite)

Mellow รองรับการอ่านและประมวลผลข้อมูล JSONL/CSV เป็นก้อน (Bounded Batch) เพื่อป้องกัน Memory บวม:

```mellow
# อ่าน JSONL ครั้งละ 2 รายการ
let batch_size = 2
let stream = data_open_jsonl("sales.jsonl", batch_size)
let rows = data_next(stream)
let total = 0

while len(rows) > 0:
    let sales = data_where(rows, "kind", "==", "sale")
    total = total + data_sum(sales, "amount")
    
    # เมื่อจำนวนแถวที่ได้น้อยกว่า batch size แปลว่าหมดไฟล์แล้ว
    if len(rows) < batch_size:
        break
    rows = data_next(stream)

print("Sales sum:", total)
```

รันสคริปต์ด้วย Data Sandbox:
```powershell
mellow run report.mellow --sandbox=data
```

---

## 10. ระบบ Concurrency (Tasks & Channels)

Mellow Native มีระบบ **Cooperative Green Threads** และ **FIFO Channels** ทำงานในระดับ Native C:

```mellow
def background_worker():
    print("Worker is processing...")

# สั่งสร้าง Task ใหม่
let task_id = spawn(background_worker)

# สลับรอบการทำงานให้ Task อื่นรัน
yield()

# สื่อสารข้าม Task ผ่าน Channel
let ch = channel()
send(ch, "data payload")
let msg = recv(ch)
print("Received:", msg)  # data payload
```

---

## 11. ระบบจัดการแพ็กเกจ (Package Management)

Mellow มีตัวจัดการแพ็กเกจในตัวโดยตรงในตัวไบนารี `mellow`:

```powershell
# สร้างแพ็กเกจใหม่
mellow pkg init my_package --name my-pkg

# ติดตั้งแพ็กเกจ
mellow pkg install core-math

# ค้นหาแพ็กเกจใน Registry
mellow pkg search math

# ตรวจสอบรายการแพ็กเกจที่ติดตั้งแล้ว
mellow pkg list
```

---

## 12. Mellow Native (Build, FFI, Export)

> รายละเอียดทางเทคนิคฉบับเต็มและเอกสารอ้างอิงสถาปัตยกรรม สามารถศึกษาได้ที่ [`docs/NATIVE_TOOLCHAIN.md`](NATIVE_TOOLCHAIN.md)

ระบบ **Mellow Native Toolchain** ขยายขีดความสามารถของ Mellow สู่ระดับ Systems Programming ทำให้ Mellow สามารถทำงานแบบ Standalone โดยไม่ต้องติดตั้ง Python หรือ C Compiler ใดๆ บนเครื่องปลายทาง:

### 12.1 การคอมไพล์เป็นไฟล์ไบนารีอิสระ (`mellow build`)
แปลงไฟล์ `.mellow` เป็น executable แบบพกพาได้ทันที:

```powershell
# Windows: PE executable (x86_64)
mellow build app.mellow -o dist/app.exe

# Cross-compile สำหรับ ARM64 Windows
mellow build app.mellow --target arm64 -o dist/app_arm64.exe

# Linux: ELF executable (ไม่ต้องมี C compiler, link ผ่าน /usr/bin/ld)
mellow build app.mellow -o dist/app

# รันไฟล์ผลลัพธ์ได้ทันทีโดยไม่ต้องมี mellow runtime ติดตั้งอยู่
./dist/app
```

### 12.2 การเรียกฟังก์ชันภาษา C ภายนอก (Universal C ABI FFI)
Mellow รองรับการโหลด Shared Library (`.dll` บน Windows, `.so` บน Linux/macOS) และผูกฟังก์ชันแบบ dynamic:

```mellow
# โหลด C runtime library (Windows)
let libc = ffi.load("msvcrt.dll")

# ผูกฟังก์ชัน: ffi.bind(lib, symbol, return_type, [arg_types])
let c_abs = ffi.bind(libc, "abs", "i64", ["i64"])

# เรียกใช้งาน: ffi.call(fn, [args])
let val = ffi.call(c_abs, [-42])
print("Abs result:", val) # 42

# คืนทรัพยากรเมื่อเสร็จสิ้น
ffi.close(libc)
```

บน Linux/macOS ใช้ `ffi.load("libc.so.6")` หรือ path ของ `.so` ที่ต้องการ

Type Descriptors ที่รองรับ:
- `void`
- `i8` / `i16` / `i32` / `i64`
- `u8` / `u16` / `u32` / `u64`
- `f32` / `f64`
- `bool`
- `str` / `string` (null-terminated `char*`)
- `ptr` (`void*`)

### 12.3 การส่งออกโค้ด Mellow เป็น C Shared Library (`mellow export`)
คุณสามารถเขียนโมดูลคำนวณใน Mellow แล้ว export เป็น `.dll` พร้อม C Header `.h` อัตโนมัติ:

```mellow
# math_lib.mellow
export def add(a: i64, b: i64): i64:
    return a + b

export def multiply(a: i64, b: i64): i64:
    return a * b
```

คอมไพล์เป็น DLL:
```powershell
mellow export math_lib.mellow -o dist/math_lib.dll
```
ระบบจะสร้างไฟล์ `dist/math_lib.dll` และ `dist/math_lib.h` พร้อมใช้งานใน C/C++:
```c
#include "math_lib.h"
#include <stdio.h>

int main(void) {
    int64_t sum = add(10, 20);
    printf("Sum from Mellow: %lld\n", (long long)sum);
    return 0;
}
```

### 12.4 Cranelift JIT / AOT (v3.1.0)
v3.1.0 เพิ่ม backend ที่ compile bytecode เป็น machine code จริงด้วย Cranelift
0.138 โดยไม่ต้องพึ่ง C compiler:

```powershell
# JIT: compile เป็น native code แล้วรันทันทีใน memory
mellow run app.mellow --jit
mellow jit app.mellow

# strict mode: fail ถ้า compile เป็น native ไม่ได้ (ไม่ fallback ไป VM)
mellow run app.mellow --jit --jit-strict

# AOT: สร้าง native executable (~17 KB บน Linux)
mellow build app.mellow -o dist/app
mellow build app.mellow --aot-strict

# บังคับใช้ VM stub แทน native code
mellow build app.mellow --vm
```

- type inference เป็น whole-program fixed point: `i64`, `f64`, `bool`, `str`,
  `I64List`, `F64List` — โค้ดที่ไม่ใส่ annotation จึงยัง compile เป็น native
  register ได้
- function call ภายในใช้ `CallConv::Fast`, list indexing/mutation ถูก inline
  พร้อม bounds check
- benchmark เทียบ `rustc --edition 2021 -O` อยู่ที่
  `benchmarks/cranelift_vs_rust/` (1M prime sieve ≈ 0.98x, Mandelbrot ≈ 1.21x,
  modulo chain ≈ 1.32x)

ดู [`NATIVE_CPU_BACKENDS.md`](NATIVE_CPU_BACKENDS.md) สำหรับรายละเอียด backend

---

## 13. ตัวอย่างโปรแกรมสมบูรณ์ (Complete Tour)

คุณสามารถทดสอบและรันตัวอย่างรวมฟีเจอร์หลักทั้งหมดที่ผ่านการทดสอบแล้วได้ทันที:

```powershell
mellow run examples\guide\tour.mellow
```

```mellow
# examples/guide/tour.mellow
let name = "Mellow"
let score = 0
print("Hello, " + name + "!")

def add(a, b):
    return a + b

score = add(score, 10)
print("Score:", score)

let items = [3, 1, 2]
items = list.push(items, 4)
print("Items:", items, "Last:", items[-1])

let player = {"name": "Hero", "hp": 100}
player = map.set(player, "mp", 30)
print(player["name"], "HP:", player["hp"], "MP:", map.get(player, "mp", 0))

let total = money_add(money("0.10", "THB"), money("0.20", "THB"))
print("Money Total:", money_format(total))

let ch = channel()
send(ch, "ping")
print("Channel message:", recv(ch))
```
