# คู่มือ Syntax Mellow Programming Language v3.3.0

เอกสารนี้เป็นคู่มือรวม syntax ทั้ง Canonical v3.3.0 (Lua + Python hybrid),
Core, Extended และ Compatibility ที่ compiler รองรับ สำหรับข้อกำหนดแบบบังคับและ
syntax ที่ล็อกแล้วของ v3 ให้ยึด [`LANGUAGE_SPEC_3_0.md`](LANGUAGE_SPEC_3_0.md)
และ [`../spec/mellow-3.3.0-stability.json`](../spec/mellow-3.3.0-stability.json)

## 0. Canonical Syntax มาตรฐานใหม่ (v3.3.0 — Lua + Python Hybrid)

MellowLang 3.3.0 ใช้ **`let` / `const` + `fn`** เป็นมาตรฐานหลัก (`local`, `var`, `keep` และ `def`, `function`, `skill` ทำงานเหมือนกันทุกประการในฐานะ alias เพื่อความเข้ากันได้ย้อนหลัง) และรองรับทั้ง **Python indentation (`:`)** กับ **Lua explicit blocks (`then` / `do` / `elseif` / `else` / `end`)**:

| หัวข้อ | มาตรฐานแนะนำ (v3.3.0) | Alias / รูปแบบที่รองรับเพิ่ม |
| --- | --- | --- |
| ตัวแปรเปลี่ยนค่าได้ | `let x = 10` หรือ `let x: int = 10` | `local`, `var`, `keep` (alias เหมือนกัน 100%) |
| ค่าคงที่ (บังคับตอน compile) | `const PI: float = 3.14` | ห้าม reassign / mutate / `+=` / `arr[i] =` / `p.x =` |
| ฟังก์ชัน | `fn add(a: int, b: int) -> int` | `def`, `function`, `skill`, `export fn`, `export def` |
| บล็อก | `then`/`do`/`end` **หรือ** `:` + indent 4 spaces | single-line `if cond then a = 1 else a = 2 end` |
| Comment | `--` (Lua) หรือ `#` (Python) | `//` |
| ค่าว่าง / ไม่เท่ากับ | `none`, `!=` | `nil`, `null`, `~=` |
| Loop & Range | `for i in 0..n`, `for i in 0..=n` | `range(...)`, `for i = 1, 10, 2 do ... end`, `repeat ... until` |
| Bitwise & Ternary | `&`, `\|`, `^`, `~`, `<<`, `>>`, `a if c else b` | `arr[i] += v`, `arr[i] \|= v`, `arr[i] <<= v` |
| Membership & Chaining | `x in xs`, `x not in xs` | `a.add(b).len_sq()`, `make_vec(1, 2).y`, `r.origin.x` |
| Self-update | `mellow update [--check\|--version\|--rollback]` | `self-update`, `upgrade` |

> **ข้อควรทราบ:** `let` และ `local` ทำงานเหมือนกัน 100% — แนะนำให้ใช้ `let` / `const` เป็นหลักเพราะสั้น อ่านง่าย และเป็นมาตรฐานในเอกสาร/ตัวอย่างทั้งหมดของ v3.3.0

---

## 1. เริ่มต้น

ไฟล์ Mellow ใช้นามสกุล `.mellow`

```mellow
let message = "Hello, Mellow!"
print(message)
```

ตรวจและรัน:

```powershell
mellow check hello.mellow
mellow run hello.mellow
```

ตั้งแต่ v3.1.0 เหลือ engine เดียว: `bin/mellow` (native C) ที่ build จาก
`scripts/build-native.sh` หรือ `./install.sh` ไม่มี Python runtime และไม่มี flag
`--engine` อีกต่อไป

**ข้อควรระวัง:** engine ไม่ fallback เมื่อเจอ syntax ที่ยังไม่รองรับ มันจะ
รายงาน syntax error ทันทีพร้อมบรรทัดและคอลัมน์

## 2. รูปแบบไฟล์และ block

Mellow แยก block ด้วย indentation แนะนำ 4 spaces และไม่ควรผสม tab กับ space

```mellow
if score >= 10:
    print("win")
    score = score + 1

print("done")
```

expression ที่อยู่ใน `()`, `[]` หรือ `{}` เขียนหลายบรรทัดได้:

```mellow
let profile = {
    "name": "Mellow",
    "skills": [
        "games",
        "tools",
        "data"
    ]
}
```

`end` และ `do ... end` ยังอ่านได้เพื่อรองรับโค้ดแบบ Lua เดิม แต่โค้ดใหม่ควรใช้
indentation อย่างเดียว

## 3. Comment

ใช้ `#` หรือ `//` ได้ทั้งบรรทัดและท้ายคำสั่ง:

```mellow
# comment แบบแนะนำ
let hp = 100  # inline comment

// alternate comment
print("https://example.com")  // comment ไม่ตัด // ใน string
```

Mellow v3.1.0 ยังไม่มี block comment

## 4. ชื่อและ keyword

ชื่อ variable และ function:

- เริ่มด้วยตัวอักษรหรือ `_`
- ตัวถัดไปเป็นตัวอักษร ตัวเลข หรือ `_`
- ตัวพิมพ์เล็กและใหญ่ถือเป็นคนละชื่อ
- แนะนำ `snake_case`

```mellow
let player_name = "Mali"
let MAX_SCORE = 100
let _internal_value = 5
```

keyword หลัก:

```text
let var keep
def fn function skill lambda return export
if elif else check also
for while loop repeat until break continue
try catch finally
true false none null
and or not
import use need as get call
print println write show precision wait stop save load put into on do end
input readline ask
```

`export def` ใช้ประกาศฟังก์ชันที่จะถูก export ผ่าน `mellow export` เป็น C ABI
(ดู §27 และ `NATIVE_TOOLCHAIN.md`)

## 5. Variable และ assignment

Mellow รองรับทั้ง style แบบ Mellow และ style ที่ใกล้ Python

แบบ Mellow ใช้ `let` เพื่อบอกเจตนาว่านี่คือชื่อใหม่:

```mellow
let score = 0
let name = "Mellow"
```

แบบ Python-style สามารถเขียน assignment โดยไม่ต้องมี `let` ได้ ถ้าชื่อนั้นยัง
ไม่มีอยู่ compiler จะสร้างชื่อใหม่ใน scope ปัจจุบันให้:

```mellow
score = 0
name = "Mellow"
```

เปลี่ยนค่าใช้ assignment เหมือนกัน:

```mellow
score = score + 10
```

ทั้งสองแบบนี้เทียบเท่ากันใน Full Native C runtime:

```mellow
let radius = 10
```

```mellow
radius = 10
```

ประกาศหรือกำหนดหลายค่าแบบขนาน:

```mellow
let x, y = 10, 20
x, y = y, x
```

`var` และ `keep` เป็น alias ของ `let`:

```mellow
var lives = 3
keep display_name = "supported"
```

Mellow เป็นภาษา dynamic typing จึงไม่ต้องประกาศ type แต่ควรรักษาชนิดข้อมูลของ
variable ให้สม่ำเสมอเพื่อให้อ่านง่าย

### Type annotation (v3.1.0)

ตั้งแต่ v3.1.0 เขียน type annotation แบบ Python/Rust ได้ เป็น **optional** —
ไม่ใส่ก็ยังรันแบบ dynamic ได้เหมือนเดิม:

```mellow
let x: int = 0
let ratio: float = 0.5
let name: str = "Mali"
let ok: bool = true

def fib(n: int) -> int:
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)
```

| ชนิดที่รองรับ | ใช้กับ |
| --- | --- |
| `int` | `i64` |
| `float` | `f64` |
| `str` | string |
| `bool` | boolean |

`> Runtime: ✅` — ต้องประกาศให้ตรงรูปแบบ `def name(a, b):`
ไม่อย่างนั้นจะได้ `Skill header must be like def name(a,b):`

### Indexed assignment (v3.1.0)

เขียนทับสมาชิก list ด้วย index ได้:

```mellow
let values = [1, 2, 3]
values[0] = 9
values[1] = values[1] + 10
print(values)
```

ภายใน native runtime นี้ compile เป็น `list.set` (syscall 227)

`> Runtime: ✅` (`assignment target must be identifier`)

ตัวอย่าง Python-style ที่รันได้ด้วย native C:

```mellow
radius = 10
y = 0 - radius

while y <= radius:
    line = ""
    x = 0 - radius

    while x <= radius:
        distance = x * x + y * y

        if distance <= radius * radius:
            line = line + "●"
        else:
            line = line + " "

        x = x + 1

    print(line)
    y = y + 1
```

## 6. ชนิดข้อมูลพื้นฐาน

### Number

```mellow
let count = 42
let price = 19.95
let negative = -7
```

มี integer และ floating-point number ไม่มี suffix ระบุชนิด

### String

ใช้ single quote หรือ double quote:

```mellow
let a = "hello"
let b = 'world'
```

escape ที่รองรับ:

```mellow
let text = "line 1\nline 2\t\"quoted\""
let unicode_text = "\u0E44\u0E17\u0E22"
```

escape หลักคือ `\n`, `\r`, `\t`, `\\`, `\"`, `\'` และ `\uXXXX`

### Boolean และค่าว่าง

```mellow
let enabled = true
let finished = false
let result = none
let also_empty = null
```

`none` และ `null` คือค่าเดียวกัน

### List

```mellow
let scores = [10, 20, 30]
let mixed = [1, "two", true, none]

print(scores[0])
print(scores[-1])
```

index เริ่มจาก `0` และ index ติดลบนับจากท้าย list

### Map

```mellow
let player = {
    "name": "Mali",
    "score": 20
}

print(player["name"])
```

key และ value เป็น expression ได้ แต่แนะนำ string key สำหรับข้อมูลทั่วไป

## 7. String interpolation

ใช้ f-string เพื่อแทรก expression:

```mellow
let name = "Mali"
let score = 42
print(f"{name} has {score + 8} points")
```

ใช้ `}}` เมื่อต้องการแสดง `}` เป็นตัวอักษร:

```mellow
print(f"value: {score}}}")
```

## 8. Operator และลำดับการคำนวณ

จากความสำคัญต่ำไปสูง:

| ระดับ | Operator |
| --- | --- |
| 1 | `or` |
| 2 | `and` |
| 3 | `== != < <= > >=` |
| 4 | `+ -` |
| 5 | `* / %` |
| 6 | `**` |
| unary | `not`, `-` |

```mellow
let total = 2 + 3 * 4
let power = 2 ** 3
let allowed = score >= 10 and enabled
let blocked = not allowed
```

ใช้วงเล็บเมื่ออยากให้เจตนาชัด:

```mellow
let result = (2 + 3) * 4
```

Mellow v3.1.0 รองรับ compound assignment `+=`, `-=`, `*=`, `/=` แล้ว แต่ยังไม่มี
`++`/`--` และ ternary operator ส่วน chained comparison เช่น `0 < x < 10` ถูก
parse ได้แต่ไม่รับประกัน semantics — เขียนเป็น `0 < x and x < 10` แทน

## 9. Output, precision, input, wait และ stop

### Output

```mellow
print("score:", score)
println("done")
write("Name: ")
show "output:", score
```

`print` และ `println` พิมพ์ค่าแล้วขึ้นบรรทัดใหม่ ส่วน `write` พิมพ์โดยไม่เติม
newline เหมาะกับ prompt/progress text ใน terminal

`show` เป็น alias แบบเก่าของ `print`

### Precision

```mellow
precision 2
print(10 / 3)
```

ใช้กำหนดรูปแบบการแสดงเลขทศนิยม

### Input

```mellow
let name = input("Name: ")
let city = readline()
print(f"Hello {name}")
```

ใน Full Native C runtime, `input(prompt)` และ `readline()` อ่าน stdin ได้โดยตรง
และคืนค่าเป็น string เสมอ. ใน sandbox บางโหมด input ถูกปิดโดยค่าเริ่มต้น เปิดด้วย:

```powershell
mellow run form.mellow --allow-ask
```

`ask(...)` และ `read_line()` เป็น alias ของ `input(...)`

### Native system built-ins

```mellow
let argv = args()
print(len(argv))
print(cwd())
sleep_ms(100)
exit(0)
```

ใน Full Native C runtime, `args()` คืนค่า argument หลัง path ของสคริปต์,
`cwd()` คืน working directory ของ process, `sleep_ms(ms)` หน่วงเวลาแบบ native,
และ `exit(code)` จบ process ด้วย exit code ที่กำหนด

### Native builtin module aliases

```mellow
import "math" as m
use sys as system
need io as out

out.println(m.sqrt(25))
out.println(system.cwd())
```

ใน Full Native C runtime รอบ v3.0.0, `import` / `use` / `need` รองรับเฉพาะ
builtin modules แบบ allowlist (`io`, `sys`, `math`, `time`, `gc`, `thread`, `chan`) และทำหน้าที่เป็น
alias ตอน compile เท่านั้น. Local file/package import ยังเป็นงานของ module
loader รอบถัดไป

### Native GC, green-thread foundation และ channels

```mellow
gc_collect()
let stats = gc_stats()
print(stats["collections"])

def worker():
    return 1

let task_id = spawn(worker)
yield()

let ch = channel()
send(ch, "hello")
print(recv(ch))
```

หรือเขียนแบบ module:

```mellow
use gc as memory
use thread as task
use chan as c

memory.collect()
task.yield()
print(task.scheduler_mode())
print(task.workers(4))
print(task.worker_count())

let mailbox = c.channel()
c.send(mailbox, "ping")
print(c.recv(mailbox))
```

ใน v3.0.0 ส่วน GC เป็น native mark/sweep สำหรับ runtime-owned native handles
และ VM heap ของ string/list/map: runtime จะ mark จาก VM stack/locals/task state
แล้ว sweep channel handles และ heap blocks ที่ไม่ reachable.
`gc_stats()["mode"]` จะเป็น `mark-sweep-native-handles`. `spawn(fn)` สร้าง
cooperative task จริง, `yield()` สลับ task แบบ round-robin และ `recv(ch)` บน
channel ว่างจะ implicit yield ถ้ามี task อื่นให้รัน. `thread.workers(n)` ตั้ง
จำนวน worker ใน topology แบบ M:N, `thread.worker_count()` อ่านค่าปัจจุบัน และ
`thread.scheduler_mode()` คืนค่า `m:n-cooperative`. ตอนนี้ worker topology อยู่
ใน C runtime แล้ว แต่การรัน bytecode แบบ parallel จริงยังรอการทำ heap/channel
ownership ให้ thread-safe ก่อน

### Wait และ stop

```mellow
wait 0.5
stop
```

`wait` อาจถูกปิดด้วย `--no-wait` หรือ sandbox profile ส่วน `stop` จบโปรแกรมทันที

## 10. Condition

รูปแบบแนะนำ:

```mellow
if score >= 80:
    print("great")
elif score >= 50:
    print("pass")
else:
    print("retry")
```

ใช้วงเล็บได้:

```mellow
if (score >= 50 and enabled):
    print("accepted")
```

รูปแบบเดิมที่ยังรองรับ:

```mellow
check score >= 80:
    show "great"
also score >= 50:
    show "pass"
else:
    show "retry"
```

ค่าที่ใช้เป็น condition จะถูกประเมินตาม truthiness ของ runtime ควรใช้ boolean
expression โดยตรงเพื่อให้โค้ดชัดเจน

`> Runtime: ✅` (`check`/`also` เป็น alias ของ `if`/`elif`)

## 11. Loop

### for-in

```mellow
for item in ["a", "b", "c"]:
    print(item)
```

### range

```mellow
for i in range(0, 5):
    print(i)
```

`range(start, stop)` ไม่รวมค่า `stop`

### tuple unpacking

```mellow
for index, value in enumerate(["a", "b"]):
    print(index, value)
```

ใช้ตัวแปรได้ 1 หรือ 2 ตัว

`> Runtime: ❌` (foreach unpacking ยังไม่ถูก lower)

### while

```mellow
let i = 0
while i < 3:
    print(i)
    i = i + 1
```

### break และ continue

```mellow
for i in range(0, 10):
    if i == 2:
        continue
    if i == 5:
        break
    print(i)
```

### repeat-until

body ทำงานอย่างน้อยหนึ่งครั้ง:

```mellow
let attempts = 0
repeat:
    attempts = attempts + 1
until attempts >= 3
```

`> Runtime: ✅` (lower เป็น jump ตรง ๆ)

### count loop

```mellow
loop 3 times:
    print(count)
```

ภายใน block มี variable `count` เริ่มจาก `0`

รูปแบบเต็มคือ `loop count < N:` ซึ่งรับ expression แทนจำนวนครั้งก็ได้

`> Runtime: ✅` — ทั้ง `loop N times:` และ `loop count < N:`
ผูกตัวแปร `count` ให้อัตโนมัติ

### older loop forms

```mellow
loop hp > 0:
    hp = hp - 1

loop item in items:
    print(item)

for i = 1, 5 do
    print(i)
end
```

numeric `for` แบบ Lua รวมปลายทางและรองรับ `start, end, step` แต่โค้ดใหม่ควรใช้
`for ... in range(...)`

`> Runtime: ❌` สำหรับ `loop <cond>:` และ `loop <x> in <list>:`
รวมถึง numeric `for i = a, b do ... end` — ยังไม่มี lowering ใน native

## 12. Function

ประกาศด้วย `def`, รับ parameter และคืนค่าด้วย `return`:

```mellow
def add(a, b):
    return a + b

let answer = add(2, 3)
print(answer)
```

function ที่ไม่มี `return` คืน `none`

### Default parameter

```mellow
def greet(name, greeting="Hello"):
    return greeting + " " + name

print(greet("Mali"))
print(greet("Mali", "Hi"))
```

`> Runtime: ✅`

### Named argument

```mellow
file_write("notes.txt", "hello", mode="w")
```

named arguments รองรับใน direct call รูปแบบ `name=value` การรองรับของแต่ละ built-in
ขึ้นกับ API นั้น

`> Runtime: ❌` (named arguments ยังไม่ถูก lower)

### First-class function

```mellow
def double(value):
    return value * 2

let operation = double
print(operation(5))

let operations = [double]
print(operations[0](6))
```

`> Runtime: ❌` — เก็บ function ไว้ในตัวแปรได้ แต่เรียกผ่าน
ตัวแปร/สมาชิก list ยังไม่ถูก lower (`CallValExpr`); เรียกด้วยชื่อ function ตรง ๆ
ได้ตามปกติ

### Inline lambda

```mellow
let square = skill(x): x * x
let add_tax = fn(value, rate=0.07): value * (1 + rate)

print(square(5))
```

lambda เป็น expression บรรทัดเดียว รูปแบบ `skill`, `fn`, `lambda`, `def` และ
`function` ใช้ได้ แต่แนะนำ `skill(...)` เพื่อแยกจาก function declaration

`> Runtime: ❌` (parser สร้าง `LambdaExpr` แต่ยังไม่ถูก lower)

### Compatibility function

```mellow
skill add(a, b):
    return a + b
```

`skill`, `fn` และ `function` เป็น alias ของ `def` เมื่อใช้ประกาศ function แบบ block

`> Runtime: ✅`

## 13. List ขั้นสูง

### Slice

```mellow
let values = [0, 1, 2, 3, 4]
print(values[1:4])
print(values[:2])
print(values[2:])
```

รูปแบบเดียวกับ string (ยังไม่รองรับใน v3.1.0 — ดูหมายเหตุท้ายหัวข้อ):

```mellow
print("mellow"[0:3])
```

หมายเหตุ: parser รับรูปแบบ `[start:stop:step]` แต่ compiler v2.9.0 ยังไม่ใช้ค่า
`step` จึงยังไม่ควรพึ่งพารูปแบบนี้

`> Runtime: ✅` — **เฉพาะ list** ยังไม่รองรับ
string slice (`"mellow"[0:3]` ยัง error) และ native จะปฏิเสธ `[start:stop:step]`
ด้วยข้อความ `slice step is not supported`

### Spread

```mellow
let middle = [2, 3]
let values = [1, *middle, 4]
```

`> Runtime: ✅` (compile เป็น `list.extend` ต่อท้ายทีละกลุ่ม)

### List comprehension

```mellow
let doubled = [x * 2 for x in [1, 2, 3]]
let evens = [x for x in range(0, 7) if x % 2 == 0]
```

comprehension รองรับ loop variable เดียวและ `if` ได้หนึ่งเงื่อนไข

`> Runtime: ❌` (`ListCompExpr` ยังไม่ถูก lower — ใช้
`for` แล้ว `list_push` แทน)

### List helper

```mellow
let values = [1, 2]
put 3 into values
print(values)
```

`put value into list_name` เป็น statement แบบเก่าสำหรับเพิ่มสมาชิก
โค้ดใหม่สามารถใช้ `list_push(values, 3)` ได้

`> Runtime: ✅` (native compile เป็น `list.push` syscall 220)

## 14. Error handling

```mellow
try:
    let value = 10 / 0
catch err:
    print("error:", err)
finally:
    print("cleanup")
```

เขียน `catch:` โดยไม่ตั้งชื่อได้ โดย runtime จะใช้ชื่อ `err`:

```mellow
try:
    risky_call()
catch:
    print(err)
```

รองรับ `try + catch`, `try + finally` หรือทั้งสามส่วน ไม่มี syntax `raise` ใน
stable core v3.1.0 ข้อผิดพลาดมาจาก runtime หรือ built-in

`> Runtime: ✅` (native ใช้ handler stack แบบ
setjmp/longjmp — `MOP_TRY_BEGIN`/`MOP_TRY_END`/`MOP_RETHROW` — และคืนข้อความ
ที่อ่านได้ เช่น `division by zero` ไม่ใช่รหัสภายใน `division_by_zero`)

พฤติกรรมที่รับประกันโดย native runtime (มี test คุมอยู่ใน
`tests/native/test_native_try_catch.py`):

- `finally` รันทั้งตอนจบปกติ, ตอนเกิด error และตอน `return` ออกจาก `try`
- error ที่เกิดในฟังก์ชันที่ถูกเรียกจาก `try` ถูกจับที่ caller ได้
- `finally` ของทุก frame ที่ถูก unwind ผ่านจะรันตามลำดับชั้นใน → นอก
- error ที่เกิดใน `catch` หรือ `finally` จะไปถึง `try` ชั้นนอก
- handler ของ frame ที่ return ไปแล้วจะไม่จับ error ของ frame อื่น

ข้อจำกัดที่ยังเหลือ: `break`/`continue` ที่กระโดดข้าม `finally` ถูกปฏิเสธตั้งแต่
compile time (`break inside try is not supported by the native runtime yet`)
เพราะ native ยังไม่รันโค้ด cleanup ตอนกระโดดออกจาก loop — ให้ย้าย
`break`/`continue` ออกนอก `try` หรือใช้ flag แล้วตรวจหลังบล็อก

## 15. Module และ import

### Allowlisted module

รูปแบบแนะนำ:

```mellow
import math as math
print(math.sqrt(81))

import money as money
print(money.format(money.of("12.34", "THB")))
```

เรียกแบบ explicit ได้:

```mellow
let root = get math.sqrt(81)
call math.sqrt(16)
```

`get` และ `call` ทำงานเหมือนกันใน expression ส่วน statement form จะทิ้งค่าที่คืนมา

### Local file

```mellow
import "mathlib.mellow" as mathlib
print(mathlib.add(2, 3))
```

### Package

```mellow
import "core-math" as core_math
use core-math as core_math
need "core-math" as core_math
```

`import`, `use` และ `need` ต้องมี `as alias` เสมอ package import ต้องผ่าน project
resolver/lockfile ส่วน local file ลงท้าย `.mellow`

ดู module ที่มีใน environment:

```powershell
mellow modules
mellow modules --json
```

## 16. Built-in ที่ใช้บ่อย

รายการนี้เป็น API มาตรฐาน ไม่ใช่ keyword ของ grammar:

```mellow
len(value)
range(start, stop)
enumerate(list)
zip(list_a, list_b)

str(value)
int(value)
float(value)
bool(value)
type(value)

list_push(items, value)
list_pop(items)
list_map(items, skill(x): x * 2)
list_filter(items, skill(x): x > 0)
list_reduce(items, skill(a, b): a + b)

map_get(data, "key", none)
map_set(data, "key", value)
map_keys(data)

string_upper(text)
string_lower(text)
string_split(text, ",")
string_join(items, ",")

json_encode(value)
json_decode(text)
```

ใช้ `mellow modules --json` เป็นรายการ API ของ module ที่ตรงกับ installation ปัจจุบัน

## 17. Money

ห้ามใช้ float ธรรมดากับกฎการเงินที่ต้องการความแน่นอน ให้สร้าง money จาก string:

```mellow
let subtotal = money("0.10", "THB")
let fee = money("0.20", "THB")
let total = money_add(subtotal, fee)

print(money_format(total))
print(money_amount(total))
print(money_currency(total))
```

API:

```text
money(value, currency="USD")
money_of(value, currency="USD")
money_add(a, b)
money_sub(a, b)
money_mul(money_value, scalar)
money_div(money_value, scalar)
money_quantize(value, scale?)
money_format(value)
money_amount(value)
money_currency(value)
money_eq(a, b)
money_lt(a, b)
money_gt(a, b)
```

money คนละสกุลเงินไม่สามารถบวก ลบ หรือเปรียบเทียบกันโดยตรง

สำหรับ rule script ที่ต้องการจำกัดการเข้าถึง network/ไฟล์ ให้ใช้ runtime flags:

```powershell
mellow run rules.mellow --net-http-allow https://api.example.com/
```

## 18. Data processing

อ่าน JSONL/CSV เป็น batch เพื่อจำกัด memory:

```mellow
let stream = data_open_jsonl("records.jsonl", 100)
let rows = data_next(stream)

while len(rows) > 0:
    let sales = data_where(rows, "kind", "==", "sale")
    let selected = data_project(sales, ["id", "amount"])
    print(data_sum(selected, "amount"))
    rows = data_next(stream)

data_close(stream)
```

API:

```text
data_open_jsonl(path, batch_size=100)
data_open_csv(path, batch_size=100)
data_next(stream)
data_close(stream)
data_cancel(stream)
data_info(stream)
data_project(rows, fields)
data_where(rows, field, operator, expected)
data_sum(rows, field)
data_sqlite_open(path=":memory:", readonly=false)
data_sqlite_query(database_or_path, sql, params=[], limit?)
data_sqlite_execute(database_or_path, sql, params=[])
data_sqlite_close(database)
```

operator ของ `data_where` คือ `==`, `!=`, `>`, `>=`, `<`, `<=`, `contains`

ใช้ parameterized SQL เสมอ:

```mellow
let rows = data_sqlite_query(
    "app.db",
    "SELECT name FROM users WHERE id = ?",
    [user_id],
    10
)
```

รันแบบอ่านข้อมูล:

```powershell
mellow run report.mellow
```

การเขียน SQLite ต้องเปิดอย่างชัดเจน:

```powershell
mellow run import.mellow --data-write
```

## 19. Immutable ledger

Ledger Core เก็บรายการบัญชีแบบ double-entry, immutable และมี hash chain:

```mellow
let empty_book = ledger_create("THB")
let book = ledger_post(
    empty_book,
    "sale-001",
    [
        {"account": "cash", "amount": "100.00"},
        {"account": "revenue", "amount": "-100.00"}
    ],
    "cash sale",
    {"order_id": "A-100"}
)

print(len(ledger_entries(empty_book)))
print(money_format(ledger_balance(book, "cash")))
print(ledger_verify(book)["ok"])
```

API:

```text
ledger_create(currency="USD")
ledger_post(ledger, transaction_id, postings, memo="", metadata={})
ledger_verify(ledger)
ledger_balance(ledger, account)
ledger_entries(ledger)
```

ผลลัพธ์ของ `ledger_post` เป็น ledger ใหม่ ตัวเดิมไม่ถูกแก้ การ post ต้องมีอย่างน้อย
2 rows, ผลรวมต้องเป็น `0.00` และ transaction id ต้องไม่ซ้ำ

Ledger Core ช่วยเรื่อง deterministic rules และ audit prototype แต่ persistence,
authentication, authorization, signature และ compliance ต้องทำใน host application

## 20. Save, load และ file

statement ระดับสูง:

```mellow
save {"score": 42} into "profile"
load "profile" into profile
print(profile["score"])
```

file API:

```mellow
file_write("notes.txt", "hello", mode="w")
file_append("notes.txt", "\nnext", mode="a")
let text = file_read("notes.txt", mode="r")
print(file_exists("notes.txt"))
```

filesystem ถูกจำกัดให้อยู่ใน sandbox root และบาง profile ปิด storage ทั้งหมด

`> Runtime: ✅` — ส่วน `file_*` API ใช้ syscalls 390-397
สำหรับ MSAV envelope

## 21. Event

ประกาศ event handler:

```mellow
on("spawn", player_id, hp):
    print(player_id, hp)
```

event ถูกส่งจาก host/CLI เช่น:

```powershell
mellow game.mellow --emit spawn --emit-args '["p1", 100]'
```

events ยังไม่อยู่ใน Full Native C Core Profile ของ v3.1.0

`> Runtime: ❌` — ต้องรันผ่าน host ที่เปิด event loop
(`mellow game.mellow --emit ...`) ไม่ใช่ `mellow run` ธรรมดา

## 22. Determinism และ sandbox

```powershell
mellow run main.mellow --seed 123
mellow run main.mellow --record run.jsonl --seed 123
mellow run main.mellow --replay run.jsonl
mellow diff first.jsonl second.jsonl
```

profile สำคัญ:

- `default`: runtime ปกติภายใต้งบและ filesystem sandbox
- `finance`: ปิด input, wait, storage, save และ network
- `data`: เปิดงานอ่านข้อมูลแบบ bounded; การเขียนต้องใช้ `--data-write`

ตรวจ environment:

```powershell
mellow doctor
```

## 23. Modern syntax และ syntax แบบเก่า

| แนะนำในโค้ดใหม่ | แบบเก่าที่ยังอ่านได้ |
| --- | --- |
| `let x = 1` | `var x = 1`, `keep x = 1` |
| `print(x)` | `show x` |
| `def add(a, b):` | `skill add(a, b):`, `fn add(a, b):` |
| `if / elif / else` | `check / also / else` |
| `while condition:` | `loop condition:` |
| `for x in values:` | `loop x in values:` |
| indentation | optional `end`, `do ... end` |
| `input(prompt)` | `ask(prompt)` |

เลือก style เดียวต่อ project และใช้ modern syntax ใน tutorial/library ใหม่

ดู §26 ประกอบ: syntax แบบเก่าบางตัว parse ได้แต่ยังไม่ถูก lower ใน IR pipeline

## 24. ขอบเขตของ v3.1.0+

- **มี** `struct` (พร้อม fields, methods, `self`, field mutation `p.x = v` / `p.x += v`), `enum` (multiline & inline พร้อมกำหนดค่า `= N`), และ `match` / `case` (รองรับ `|` และ `case _:`) ทั้งใน VM และ Cranelift JIT/AOT
- **มี** static type annotation แบบ optional (`let x: int = 0`, `def f(n: int) -> int:`) และ indexed assignment (`items[0] = value`)
- **มี** parallel assignment / swap / unpack (`let a, b = 1, 2`, `a, b = b, a`), list comprehension (`[x * 2 for x in xs if ...]`), `for i, v in enumerate(xs):`, และ string slice (`s[1:4]`)
- **มี** first-class function calls (`f_var(1)`), inline lambda (`lambda x: ...`, `fn(x): ...`, `skill(x): ...`), และ `raise` / `throw` ที่จับได้ด้วย `try` / `catch` / `finally`
- ยังไม่มี class inheritance, decorator, `async/await`, และ generator (`yield()` เป็น native builtin call ไม่ใช่ generator keyword)
- events, debugger และ record/replay ยังไม่อยู่ใน Full Native C Core Profile
- framework, agents, MMG, desktop และ package platform เป็น extended surface ไม่ใช่ grammar หลักของภาษา

## 25. ตรวจ syntax ก่อนใช้งาน

```powershell
mellow check app.mellow
mellow run tests\fixtures\full_native_core.mellow
```

`mellow check` ใช้ native compiler ตัวเดียวกับตอนรัน จึงตรวจได้ว่าโค้ดจะรันได้จริง
ไม่ใช่แค่ parse ผ่าน

## 26. ตารางสรุป runtime support

ตารางนี้สรุปผลการทดสอบจริงบน v3.1.0 หลังถอด Python engine ออก เหลือคอลัมน์
เดียวคือ `bin/mellow` (native C)

| Feature | `bin/mellow` |
| --- | --- |
| `let` / `var` / `keep`, assignment, `+=` | ✅ |
| `def` + `return` + default parameter | ✅ |
| `if` / `elif` / `else` | ✅ |
| `while`, `for ... in range(...)`, `break`, `continue` | ✅ |
| list/map literal, index, `f-string` | ✅ |
| `struct` (fields, methods, mutation) | ✅ (VM + Cranelift) |
| `enum` และ `match` / `case` (`\|`, `_`) | ✅ (VM + Cranelift) |
| parallel assign `let x, y = 1, 2`, swap, unpack | ✅ (VM + Cranelift) |
| `check` / `also` alias | ✅ |
| `skill` / `fn` / `function` block alias | ✅ |
| `put ... into list` | ✅ |
| `loop <cond>:` / `loop x in list:` / `for i = a, b do` | ❌ |
| `loop N times:` / `loop count < N:` | ✅ |
| `repeat ... until` | ✅ |
| `try` / `catch` / `finally` + `raise` / `throw` | ✅ |
| `break` / `continue` ข้าม `finally` | ❌ (compile error) |
| slice `a[1:4]` (list และ string) | ✅ |
| spread `[1, *xs]` | ✅ |
| list comprehension `[x * 2 for x in xs if ...]` | ✅ (VM + Cranelift) |
| inline lambda `lambda x: ...` / `fn(x): ...` / `skill(x): ...` | ✅ (VM + Cranelift) |
| first-class call `f_var(1)` | ✅ (VM + Cranelift) |
| `for i, v in enumerate(...)` / destructured `for` | ✅ (VM + Cranelift) |
| type annotation, `arr[i] = v` | ✅ (VM + Cranelift) |

## 27. Native backend: JIT และ AOT (v3.1.0)

v3.1.0 เพิ่ม backend ที่ compile bytecode เป็น machine code จริงด้วย Cranelift
0.138 (`native/cranelift/`) ไม่ต้องใช้ C compiler:

```powershell
# JIT: compile แล้วรันทันทีใน memory (fallback ไป VM ได้)
mellow run app.mellow --jit
mellow jit app.mellow
mellow run app.mellow --jit --jit-strict

# AOT: สร้าง ELF object แล้ว link เป็น executable (~17 KB บน Linux)
mellow build app.mellow -o dist/app
mellow build app.mellow --aot-strict
mellow build app.mellow --vm        # บังคับใช้ VM stub แทน native code
```

- `--jit-strict` / `--aot-strict` = fail ถ้า compile เป็น native ไม่ได้
  (ไม่ fallback)
- type inference เป็นแบบ whole-program fixed point: `i64`, `f64`, `bool`, `str`,
  `I64List`, `F64List` — untyped script จึง compile เป็น native register ได้
- benchmark เทียบ `rustc -O` อยู่ที่ `benchmarks/cranelift_vs_rust/`

ดูรายละเอียดสถาปัตยกรรมที่ [`NATIVE_CPU_BACKENDS.md`](NATIVE_CPU_BACKENDS.md)

ดู stable core และความสามารถ runtime เพิ่มเติม:

- `docs/STABLE_CORE.md`
- `docs/CAPABILITIES.md`
- `docs/CLI.md`
- `docs/STYLE_GUIDE.md`
