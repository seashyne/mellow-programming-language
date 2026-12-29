# MellowLang AI Compact Mode Guide (`@mai1` / `.mai`, v3.10.0)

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
| `F f(x:i)->i=>x*2` | `function f(x: int) -> int\n    return x * 2\nend` | ฟังก์ชันคืนค่าบรรทัดเดียว (`EF ...=>...` ใช้ได้เช่นกัน) |
| `EF name(a:i)->i{ ... }` | `export fn name(a: int) -> int ... end` | ฟังก์ชัน export (C ABI) |
| `I mod as alias` | `import mod as alias` | นำเข้าโมดูล/แพ็กเกจ (รองรับ `I "pkg:..." as m`; ตัวแปรชื่อ `I` เช่น `I=10` ไม่ถูกแปลง) |
| `(params)=>expr` | `fn(params): expr` | Inline lambda (รองรับ `()=>42`, `(x:i)=>x*2`, ซ้อน `(a)=>(b)=>a+b`) |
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
| `# comment` | `# comment` | คอมเมนต์ทั้งแบบบรรทัดแยก และแบบ **inline ท้ายบรรทัด** (เช่น `L x=1 # note` หรือใน `[...]`/`{...}` หลายบรรทัด) |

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

# รัน ตรวจแบบ JSON, เทส, และคอมไพล์เป็น Cranelift native binary ได้ตรง ๆ จาก .mai!
# (ตั้งแต่ v3.10.0+ ข้อความ error ชี้กลับเลขบรรทัดจริงของไฟล์ .mai และรองรับ statement ยาวไม่จำกัด 1,024 bytes)
mellow check --strict --json /tmp/quickstart.mai
mellow test --json tests/
mellow run /tmp/quickstart.mai
mellow run --jit-strict /tmp/quickstart.mai
mellow build --aot-strict /tmp/quickstart.mai -o /tmp/quickstart

# แปลงกลับ AI Compact -> Human Clean `end` (พร้อมเก็บเข้า Git ให้คนรีวิว)
mellow fmt --to-human /tmp/quickstart.mai > /tmp/quickstart_human.mellow
mellow check --strict --json /tmp/quickstart_human.mellow
```

---

## 5. ข้อดี, การลด BPE Token และข้อควรระวัง (v3.9.x)

- **ความเข้ากันได้ย้อนหลัง `@mai1`**: ไฟล์ `@mai1` เดิมที่ใช้ `import mod as alias`, `F f(){R x}`, `fn(x): ...`, `lambda x: ...` และ `# comment` บรรทัดแยกยังคงทำงานได้ 100%
- **Item 4 (Operator & Type Spacing Optimization + Ambiguity Guards)**: ลดช่องว่างรอบตัวดำเนินการ (`+`, `-`, `*`, `/`, `%`, `<`, `>`, `&`, `|`, `^`, `=`, `,`, `:`, `==`, `!=`, `<=`, `>=`, `<<`, `>>`, `**`, `+=`..`>>=`, `->`, `=>`) และช่องว่างหลัง `:` / `->` สำหรับชนิดข้อมูลผู้ใช้ (`a:Vec2`, `->Vec2`) โดยคง string literals ไว้ตามเดิม และมี guard ป้องกันความกำกวม:
  - `--` comment collision (`a - -1` -> `a- -1`, ไม่รวมเป็น `--`)
  - `//` comment collision (`a / / b` -> `a/ /b`, ไม่รวมเป็น `//`)
  - `* *` power collision (`a * *b` -> `a* *b`, ไม่รวมเป็น `**`)
  - `! ` raise guard (`! "msg"` คงช่องว่างหลัง `!` แยกจาก `!=`)
  - `..` / `..=` range และช่องว่างหลัง keyword ก่อน unary (`for x in -2..=2`, `[x for x in -2..=2 if -x<0]`)
- **ผลวัด BPE Token จริง (Qwen2.5-Coder 151k BPE tokenizer, offline)**:
  - **10-file `.mellow` corpus**: Human `6,200 B / 2,037 tok` -> `.mai` ก่อนปรับ Item 4 `4,720 B (-23.9%) / 1,810 tok (-11.1%)` -> `.mai` หลังปรับ Item 4 `4,547 B (-26.7%) / 1,725 tok (-15.3%)` (ลดเพิ่มอีก **-85 BPE tokens**)
  - **Synthetic shorthand micro-corpus** (ครอบคลุม `I ... as ...`, `F/EF ...=>...`, `(params)=>body`, inline `# comment`): Human `759 B / 272 tok` -> `.mai` `498 B (-34.4%) / 228 tok (-16.2%)`
- **Source Map ระดับ Line + Column และรองรับ `import`**: `mellow check [--json]`, `mellow lsp` และ runtime error บน `.mai` รายงานทั้งเลขบรรทัดและคอลัมน์จริงของคำสั่งย่อยหลัง `;` และยังทำงานได้แม้ไฟล์ `.mai` มีการขยายบรรทัดจาก `import` แพ็กเกจ
- **Functional List Pipelines**: ใช้คู่กับ lambda ย่อได้โดยตรง เช่น `prices.filter((x)=>x>100).map((x)=>x*1.07).sum()` และ `xs.fold(0,(a,x)=>a+x)`
- **Dynamic Buffers**: `mellow_ai_encode.inc` และ `mellow_ai_decode.inc` ใช้ `FmtBuf` ทั้งหมด — รองรับ map/list หรือ statement ยาวหลาย KB โดยไม่ถูกตัดที่ 1,024 bytes
- **Safe `K`/`Z` continuation**: `K` (`catch`) และ `Z` (`finally`) หลัง `}` จะถูกนับเป็น continuation เฉพาะเมื่อตามด้วยช่องว่าง, `{`, tab หรือจบไฟล์ จึงไม่ชนกับชื่อฟังก์ชันอย่าง `Key()` หรือ `Zero()`
- **ขอบเขตที่ยังแชร์กับ `.mellow`**: ซ้อน block ลึกสุด 64 ชั้น, closures capture by value, และยังแนะนำให้เก็บโค้ดหลักใน Git เป็น `.mellow`

---

## 6. System Prompt สำเร็จรูป (ก็อปปี้ไปให้ AI Agent ใช้ได้เลย)

```text
Write MellowLang in AI Compact Mode (@mai1):
Start with `@mai1`. Separate top-level items by newlines and inner statements with `;`.
Blocks use `{}` (no indentation).
Keywords: I=import (... as ...), F=function, EF=export fn, S=struct, E=enum, L=let, C=const,
R=return, ?=if, |=elif, :=else, @=for, W=while, M=match, ==case (close match with }}),
T=try, K=catch, Z=finally, !=raise (space after !), B=break, N=continue, P=print.
Shorthands: `F f(x:i)->i=>x*2` (or `EF ...=>...`) for single-expr functions, `(x)=>expr` for lambdas.
Types after `:` or `->`: i=int, f=float, s=str, b=bool, n=none, a=any, ls=list, mp=map.
`# comment` works on its own line or inline at the end of a line.
Verify with `mellow check --strict --json <file.mai>` and `mellow test --json`.
Always convert to human mode with `mellow fmt --to-human` before committing to git.
```
