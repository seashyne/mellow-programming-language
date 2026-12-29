# MellowLang Canonical Syntax Guide (v3.8.0 — Clean `end` Edition)

คู่มือฉบับหลักของ **MellowLang** ที่ล็อก **หนึ่งมาตรฐานเดียวทั้งภาษา** โดยออกแบบให้:
- **มนุษย์อ่านและเขียนง่าย**: ไม่มี `;`, ไม่มี `{}` รก, ไม่มี `then`/`do`/`:` บนหัวบล็อก, และไม่บังคับเขียน type ทุกบรรทัด
- **Copy-paste ไม่มีวันพัง**: ทุกบล็อกปิดด้วย `end` ชัดเจน ต่อให้วางโค้ดในแชทแล้ว indentation หายก็ยังคอมไพล์และทำงานเหมือนเดิม
- **ระดับเดียวกันทั้งภาษา**: `let` / `const` / `function` *(ตัวย่อ `fn`)* / `struct` / `enum` / `match` / `if` / `elif` / `else` / `for` / `while` / `try` / `catch` / `finally` / `raise` / `end`
- **Dual Syntax (v3.8.0)**: ภาษาเดียวกันมีโหมด AI กะทัดรัด (`@mai1` / `.mai`) ที่แปลงไป-กลับได้ 100% ดู [`AI_SYNTAX.md`](AI_SYNTAX.md)
- **เร็วระดับ native**: คอมไพล์ผ่าน Cranelift JIT/AOT เป็นไฟล์ executable ~16.7 KB ใกล้ `rustc -O` (ไม่ต้องมี Python)

ตรวจสอบความตรงตามมาตรฐานได้ด้วย:

```bash
mellow check --strict your_file.mellow
```

---

## 1. ตัวแปร ค่าคงที่ และ Type (Optional)

ไม่ต้องเขียน type ก็ได้ (`let x = 10`) — แต่ถ้าเขียน `: int`, `: float`, `: str`, `: bool`, หรือชื่อ `struct` compiler จะตรวจ type mismatch ให้ทันทีตอนคอมไพล์

```mellow
let name = "Mali"
let hp = 100
let ratio: float = 0.75
const MAX_HP = 100

hp -= 25
# MAX_HP = 200  -> compile error: cannot reassign const variable
# let n: int = "oops" -> compile error: type mismatch
```

- `let` — ตัวแปรที่เปลี่ยนค่าได้
- `const` — ค่าคงที่ (ห้าม `=`, `+=`, `arr[i] =`, หรือ `obj.field =` หลังประกาศ)
- `#` — comment แบบเดียวทั้งภาษา

---

## 2. ฟังก์ชัน และ Lambda

```mellow
function greet(user)
    return "Hello " + user
end

function add(a: int, b: int) -> int
    return a + b
end

# Inline lambda และตัวย่อ fn (ใช้เป็น shorthand alias ได้ตลอด)
let double = fn(x): x * 2

print(greet("Mali"), add(2, 3), double(21))
```

สำหรับสร้าง shared library (C ABI) ด้วย `mellow export`:

```mellow
export function scale(x: int) -> int
    return x * 10
end
```

---

## 3. เงื่อนไข ลูป และ Range

ทุกบล็อกปิดด้วย `end` และ **ไม่ต้องใส่ `then`, `do`, หรือ `:`**

```mellow
let score = 82

if score >= 80
    print("A")
elif score >= 60
    print("B")
else
    print("C")
end

# Range แบบครึ่งเปิด (0..5 -> 0,1,2,3,4) และแบบรวมปลาย (0..=5 -> 0,1,2,3,4,5)
let total = 0
for i in 0..=10
    if (i & 1) == 0
        total += i
    end
end
print(total)

# วนลูปใน list และ while
let items = ["a", "b", "c"]
for item in items
    print(item)
end

for idx, val in enumerate(items)
    print(idx, val)
end

let k = 0
while k < 3
    k += 1
end
```

*(ใช้ `break` และ `continue` ได้ตามปกติใน `for`/`while`)*

---

## 4. `struct`, `enum`, และ `match`

```mellow
struct Player
    name: str
    hp: int

    fn damage(self, amount: int) -> int
        self.hp -= amount
        return self.hp
    end
end

enum State
    Idle
    Running
    Paused = 10
    Done
end

fn state_code(s: int) -> int
    match s
        case State.Idle
            return 0
        case State.Running | State.Paused
            return 1
        case State.Done
            return 2
        case _
            return -1
    end
end

let p = Player("Mali", 100)
p.damage(25)
print(p.name, p.hp, state_code(State.Paused))
```

รองรับ chaining บน `struct` เช่น `a.add(b).len_sq()`, `make_vec(1.0, 2.0).y`, และ `rect.origin.x`

---

## 5. List, Map, Slicing, Destructuring, Comprehension

```mellow
let nums = [1, 2, 3, 4, 5]
nums.push(6)                  # หรือ nums = list.push(nums, 6)
nums[0] += 9

let evens = [n * 2 for n in nums if n % 2 == 0]
let piped = nums.filter(fn(x): x % 2 == 0).map(fn(x): x * 2).sum()
let prod = nums.fold(1, fn(acc, x): acc * x)
print(evens, piped, prod, nums.len(), 4 in nums, 99 not in nums)

let a, b = 10, 20
a, b = b, a
print(a, b)

let text = "  mellowlang  "
print(text.trim().upper(), text.trim()[0:6])

let meta = {"lang": "mellow", "version": 3}
print("lang" in meta, meta["lang"])
```

---

## 6. Ternary, Bitwise, และค่าว่าง

```mellow
let hp = 40
let status = "ok" if hp > 0 else "ko"
let flags = (1 << 3) | (1 << 1)
let masked = flags & 10
let missing = none

print(status, flags, masked, missing == none, 1 != 2)
```

---

## 7. Error Handling (`try` / `catch` / `finally` / `raise`)

```mellow
try
    let x = -1
    if x < 0
        raise "value must be non-negative"
    end
catch e
    print("caught:", e)
finally
    print("done")
end
```

---

## 8. สรุปตาราง Canonical v3.5.0 เทียบกับ Alias เก่า

*(ดูรายการ alias ครบทุกหมวดรวม Type, Module, Built-in และ Method ได้ที่ [`ALIASES.md`](ALIASES.md))*

`mellow run` ยังรันไฟล์เก่าที่ใช้ alias เหล่านี้ได้ 100% เพื่อไม่ให้โค้ดเดิมพัง — แต่ `mellow check --strict` จะแจ้งบรรทัดและวิธีแก้ให้ตรงมาตรฐานเดียว:

| หมวด | Canonical v3.5.0 (แนะนำใช้ชุดนี้ชุดเดียว) | Legacy Alias (รองรับใน `mellow run` เท่านั้น) |
| --- | --- | --- |
| ตัวแปร / ค่าคงที่ | `let x = 10`, `const PI = 3.14` | `local`, `var`, `keep` |
| ฟังก์ชัน / Lambda | `function f(a)`, `export function`, ตัวย่อ `fn` / `fn(x): x * 2` | `def`, `export def`, `skill`, `lambda` |
| บล็อก | เปิดธรรมดา (ไม่มี `:`, `then`, `do`) ปิดด้วย `end` | `:` + indent, `then`, `do`, `repeat`/`until` |
| Comment | `# comment` | `--`, `//` |
| เงื่อนไข / Match | `if` / `elif` / `else` / `match` / `case` ... `end` | `check`, `also`, `elseif` |
| ลูป / ช่วง | `for i in 0..n` / `0..=n` / `while cond` ... `end` | `for i = a, b`, `loop` |
| ค่าว่าง / เปรียบเทียบ | `none`, `true`, `false`, `==`, `!=` | `nil`, `null`, `~=` |
| Error | `try` / `catch` / `finally` / `raise` ... `end` | `throw` |
| I/O & Lists | `print(...)`, `list.push(xs, val)` | `show`, `put ... into` |

---

## 9. คำสั่งใช้งานจริง (CLI)

```bash
mellow fmt --write messy.mellow                    # จัดรูปแบบและอัปเกรดโค้ดเก่าเป็น Clean `end`
mellow fmt --to-ai examples/quickstart.mellow      # แปลงเป็น AI Compact Mode (`@mai1`)
mellow fmt --to-human app.mai                      # แปลงกลับเป็น Human Clean `end`
mellow fmt --check examples/quickstart.mellow      # ตรวจ format (CI-friendly)
mellow check --strict examples/quickstart.mellow   # ตรวจมาตรฐานเดียวทั้งไฟล์ (มี caret `^` เมื่อผิด syntax)
mellow run examples/quickstart.mellow              # รันบน Native C VM
mellow run --jit-strict examples/quickstart.mellow # รันผ่าน Cranelift native JIT
mellow build --aot-strict examples/quickstart.mellow -o quickstart  # คอมไพล์เป็น ~16.7 KB binary
mellow update --check                              # เช็กอัปเดตเวอร์ชันใหม่
mellow update                                      # อัปเดตตัวเองพร้อมตรวจ SHA-256
mellow update --rollback                           # ย้อนกลับเวอร์ชันก่อนหน้า
```
