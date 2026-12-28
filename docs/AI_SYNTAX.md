# MellowLang AI Compact Mode Guide (`@mai1` / `.mai`, v3.8.0)

**AI Compact Mode** คือ syntax แบบที่สองของ MellowLang ที่ออกแบบมาสำหรับ **AI / Agent / Tool** เขียนและอ่านด้วยจำนวนตัวอักษรและ token ที่สั้นที่สุด โดยไม่มีปัญหา indentation — **ใช้ compiler, bytecode VM, และ Cranelift JIT/AOT ชุดเดียวกับโหมดมนุษย์ (`Clean end`) 100%** และแปลงไป-กลับได้แบบไม่เสียความหมาย:

```text
  Human Mode (.mellow: function ... end)   <===>   AI Compact Mode (.mai / @mai1)
        mellow fmt --to-ai <file>                        mellow fmt --to-human <file>
```

---

## 1. เมื่อไหร่ควรใช้โหมดไหน

| โหมด | เหมาะกับ | คำสั่ง |
| --- | --- | --- |
| **Human Mode (`.mellow`)** | เก็บใน Git, รีวิว diff, สอน/อ่านโค้ด (`function`, `let`, `const`, `end`) | `mellow check --strict app.mellow` |
| **AI Compact Mode (`.mai` หรือขึ้นต้นด้วย `@mai1`)** | ลด token ตอนส่ง/รับจาก LLM, ตัดปัญหา whitespace/indent, เขียนโค้ดกะทัดรัดใน pipeline | `mellow run app.mai` / `mellow build --aot-strict app.mai -o app` |

---

## 2. ตารางคำสั่งย่อทั้งหมด (AI Compact Mode `@mai1`)

### โครงสร้างและคำสั่งหลัก
*(ตัวพิมพ์ใหญ่เท่านั้น เพื่อไม่ชนกับชื่อตัวแปรตัวพิมพ์เล็กอย่าง `f`, `r`, `s`, `i`, `w`, `m`)*

| AI Compact (`@mai1`) | Human Mode (Clean `end`) | หมายเหตุ |
| --- | --- | --- |
| `F name(a:i,b:i)->i{ ... }` | `function name(a: int, b: int) -> int ... end` | ฟังก์ชันปกติ |
| `EF name(a:i)->i{ ... }` | `export function name(a: int) -> int ... end` | ฟังก์ชัน export (C ABI) |
| `S Name{x:i;y:i;F m(self){...}}` | `struct Name ... end` | Struct + method |
| `E Name{Ok=1;Err=2}` | `enum Name ... end` | Enum |
| `L x=10` / `L x:i=10` | `let x = 10` / `let x: int = 10` | ตัวแปรเปลี่ยนค่าได้ |
| `C MAX=100` | `const MAX = 100` | ค่าคงที่ |
| `R expr` / `R` | `return expr` / `return` | คืนค่า |
| `?cond{...}` | `if cond ... end` | เงื่อนไขแรก |
| `\|cond{...}` | `elif cond ... end` | เงื่อนไขถัดไป (ต่อท้าย `}`) |
| `:{...}` | `else ... end` | กรณีอื่น (ต่อท้าย `}`) |
| `@v in xs{...}` | `for v in xs ... end` | ลูป `for` (`0..n`, `0..=n`, list) |
| `W cond{...}` | `while cond ... end` | ลูป `while` |
| `M x{=1{...}=_{...}}` | `match x` / `case 1` / `case _` / `end` | Pattern matching (ปิดด้วย `}}` เพราะปิดทั้ง `case` และ `match`) |
| `T{...}K e{...}Z{...}` | `try ... catch e ... finally ... end` | Error handling (`K{...}` สำหรับ catch ไม่ระบุชื่อ) |
| `! "msg"` | `raise "msg"` | โยน error (เว้นวรรคหลัง `!` เพื่อไม่ชน `!=`) |
| `B` / `N` | `break` / `continue` | ควบคุมลูป |
| `P(a,b)` | `print(a, b)` | แสดงผล |
| `;` | ขึ้นบรรทัดใหม่ | คั่นคำสั่งภายในบล็อกเดียวกัน |
| `# comment` | `# comment` | คอมเมนต์ (อยู่บรรทัดแยกของตัวเอง) |

### ตัวย่อชนิดข้อมูล (Type Hints — นอก `{}`/`[]` และ string)

| AI Type | Human Type |
| --- | --- |
| `i` | `int` |
| `f` | `float` |
| `s` | `str` |
| `b` | `bool` |
| `n` | `none` |
| `a` | `any` |
| `ls` | `list` |
| `mp` | `map` |

> **ข้อสำคัญ**: Map literal อย่าง `{"env":"prod","n":5}` ใช้ `{}` ในตำแหน่ง expression จึงไม่ชนกับ `{}` ของบล็อก และไม่ถูกแปลงค่าข้างในเป็น type hint!

---

## 3. ตัวอย่างเทียบจริง (Human ↔ AI)

### Human Mode (`.mellow`)
```mellow
const LIMIT = 5

function classify(n: int) -> str
    if n < 0
        return "neg"
    elif n == 0
        return "zero"
    else
        return "pos"
    end
end

enum State
    Ok = 1
    Err = 2
end

function state_name(st: int) -> str
    match st
        case State.Ok
            return "ok"
        case State.Err
            return "err"
        case _
            return "?"
    end
end

let cfg = {"env": "prod", "n": LIMIT}
let i = 0
let acc = 0
for k in 0..LIMIT
    if k == 2
        continue
    end
    acc += k
end
while i < 2
    i += 1
end
try
    raise "boom"
catch e
    print(e)
finally
    print("done")
end
print(classify(-1), classify(0), classify(3), state_name(State.Ok), cfg["env"], acc, i)
```

### AI Compact Mode (`.mai`)
```text
@mai1
C LIMIT=5
F classify(n:i)->s{?n<0{R "neg"}|n==0{R "zero"}:{R "pos"}}
E State{Ok=1;Err=2}
F state_name(st:i)->s{M st{=State.Ok{R "ok"}=State.Err{R "err"}=_{R "?"}}}
L cfg={"env":"prod","n":LIMIT};L i=0;L acc=0
@k in 0..LIMIT{?k==2{N};acc+=k}
W i<2{i+=1}
T{! "boom"}K e{P(e)}Z{P("done")}
P(classify(-1),classify(0),classify(3),state_name(State.Ok),cfg["env"],acc,i)
```

---

## 4. คำสั่ง CLI ใช้งานจริง

```bash
# แปลง Human -> AI Compact (แสดงออก stdout หรือเขียนไฟล์)
mellow fmt --to-ai examples/quickstart.mellow > /tmp/quickstart.mai

# รัน ตรวจ และคอมไพล์เป็น Cranelift native binary ได้ตรง ๆ จาก .mai!
mellow check --strict /tmp/quickstart.mai
mellow run /tmp/quickstart.mai
mellow run --jit-strict /tmp/quickstart.mai
mellow build --aot-strict /tmp/quickstart.mai -o /tmp/quickstart

# แปลงกลับ AI Compact -> Human Clean `end` (พร้อมเก็บเข้า Git ให้คนรีวิว)
mellow fmt --to-human /tmp/quickstart.mai > /tmp/quickstart_human.mellow
mellow check --strict /tmp/quickstart_human.mellow
```

---

## 5. System Prompt สำเร็จรูป (ก็อปปี้ไปให้ AI Agent ใช้ได้เลย)

```text
Write MellowLang in AI Compact Mode (@mai1):
Start with `@mai1`. Separate statements with `;`. Blocks use `{}` (no indentation).
Keywords: F=function, EF=export function, S=struct, E=enum, L=let, C=const,
R=return, ?=if, |=elif, :=else, @=for, W=while, M=match, ==case (close match with }}),
T=try, K=catch, Z=finally, !=raise (space after !), B=break, N=continue, P=print.
Types after `:` or `->`: i=int, f=float, s=str, b=bool, n=none, a=any, ls=list, mp=map.
Always convert to human mode with `mellow fmt --to-human` before committing to git.
```
