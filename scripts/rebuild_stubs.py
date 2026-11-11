import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
zig = root / 'tools' / 'zig' / 'zig-x86_64-windows-0.16.0' / 'zig.exe'

srcs = [
    str(root / 'native' / 'standalone' / 'stubs' / 'stub_runner.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_core.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_syscalls.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_save.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_platform.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_money.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_ledger.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_storage.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_debug.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_scheduler.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_packages.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_pkg.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_server.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowrt_sm_cli.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowc.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowc_lexer.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowc_modules.c'),
    str(root / 'native' / 'standalone' / 'src' / 'mellowc_parser.c'),
    str(root / 'native' / 'sm' / 'src' / 'sm_native.c'),
    str(root / 'native' / 'standalone' / 'vendor' / 'sqlite' / 'sqlite3.c'),
]

includes = [
    f"-I{root / 'native' / 'standalone' / 'include'}",
    f"-I{root / 'native' / 'sm' / 'include'}",
    f"-I{root / 'native' / 'standalone' / 'vendor' / 'sqlite'}",
]

out_x64 = root / 'share' / 'mellow' / 'stubs' / 'stub_x86_64.exe'
out_arm64 = root / 'share' / 'mellow' / 'stubs' / 'stub_arm64.exe'

print("Compiling stub_x86_64.exe...")
cmd_x64 = [str(zig), 'cc', '-target', 'x86_64-windows', '-O2', '-o', str(out_x64)] + srcs + includes + ['-lws2_32']
subprocess.check_call(cmd_x64)
print("Compiled stub_x86_64.exe successfully")

print("Compiling stub_arm64.exe...")
cmd_arm64 = [str(zig), 'cc', '-target', 'aarch64-windows', '-O2', '-o', str(out_arm64)] + srcs + includes + ['-lws2_32']
subprocess.check_call(cmd_arm64)
print("Compiled stub_arm64.exe successfully")
