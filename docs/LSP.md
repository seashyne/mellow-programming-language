# Editor support (LSP)

**Python LSP server ถูกถอดออกใน MellowLang 3.1.0** คำสั่ง `mellow lsp` ไม่มีอยู่แล้ว
เพราะ CLI เหลือ binary C ตัวเดียวและไม่มี language server ติดไปด้วย

## สิ่งที่ยังใช้ได้

- Syntax highlighting, bracket matching และ comment toggling สำหรับไฟล์ `.mellow`
  ผ่าน VS Code extension ที่มากับ repo (`vscode-extension/`)
- `mellow check <file>` เป็น syntax/semantic check ที่เร็วและเอาไปใช้ใน
  pre-commit hook, CI หรือ editor build command ได้
- `mellow run <file>` สำหรับ feedback ทันที

## สิ่งที่หายไป

- diagnostics จาก language server (hover, go-to-definition, completion,
  rename, formatting)
- `mellow fmt` ซึ่งอยู่ใน Python tooling layer เดียวกัน

extension จะตรวจว่าไม่มี server แล้วเขียนข้อความลง output channel แทนการ retry
ดังนั้นติดตั้งไว้ก็ยังปลอดภัย

## ถ้าจะทำ language server ใหม่

ควรเป็น client บาง ๆ ที่อ่านผลจาก `mellow check` แทนการเขียนภาษาใหม่
อีกรอบ เพราะ native compiler ผลิต diagnostic รูปแบบ `file:line:col: message`
อยู่แล้ว (ถ้าต้องการ machine-readable ให้เพิ่ม `--json` ที่คำสั่งนี้ก่อน)
