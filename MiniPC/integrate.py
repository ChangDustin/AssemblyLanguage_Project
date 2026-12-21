"""integrate.py — 把組員交回來的 MiniPC_B_<學號>.zip 整合進主專案

用法：python integrate.py <zip 路徑>      例：python integrate.py C:\\Users\\me\\Downloads\\MiniPC_B_<學號>.zip
流程：安全解壓 → 備份目前版本到 backup\\<時間>\\ → 換上組員的檔案 → build.bat（組譯 + 全部測試）
      → 失敗就自動還原；成功就把組員的示範程式各跑一次。
"""
import shutil
import subprocess
import sys
import time
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
NEEDED = {"src/Memory.asm", "src/IO.asm", "src/ALU.asm", "src/loader.c", "src/disasm.c", "tools/mpcasm.py"}
RENAME = {"NOTES.md": "teammate_NOTES.md", "test_log.txt": "teammate_test_log.txt"}


def read_zip(path):
    """只取我們要的檔案；路徑可疑或檔案過大就拒絕（zip 是外部來的資料）"""
    files = {}
    with zipfile.ZipFile(path) as z:
        for info in z.infolist():
            if info.is_dir():
                continue
            parts = info.filename.replace("\\", "/").split("/")
            if len(parts) < 2 or ".." in parts or ":" in info.filename or info.filename.startswith("/"):
                sys.exit(f"拒絕：zip 裡有可疑的路徑 {info.filename}")
            rel = "/".join(parts[1:])                  # 去掉最外層 MiniPC_B_xxx/
            is_prog = len(parts) == 3 and parts[1] == "programs" and rel.endswith(".mpc")
            if rel not in NEEDED and rel not in RENAME and not is_prog:
                print(f"  略過 {rel}")
                continue
            if info.file_size > 1_000_000:
                sys.exit(f"拒絕：{rel} 太大（{info.file_size} bytes）")
            files[rel] = z.read(info)
    missing = NEEDED - files.keys()
    if missing:
        sys.exit(f"zip 裡缺少：{', '.join(sorted(missing))}（請組員用 pack.py 重新打包）")
    return files


def build():
    return subprocess.run(["cmd", "/c", str(ROOT / "build.bat")], cwd=ROOT).returncode == 0


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 1
    files = read_zip(sys.argv[1])
    backup = ROOT / "backup" / time.strftime("%Y%m%d_%H%M%S")
    dest = {rel: ROOT / RENAME.get(rel, rel) for rel in files}

    for rel, path in dest.items():                       # 1. 備份
        if path.exists():
            (backup / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, backup / rel)
    for rel, path in dest.items():                       # 2. 換上組員的版本
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(files[rel])
        print(f"  更新 {path.relative_to(ROOT)}")

    if not build():                                      # 3. 組譯 + 測試
        for rel, path in dest.items():
            if (backup / rel).exists():
                shutil.copy2(backup / rel, path)
            else:
                path.unlink()
        build()
        print("\n整合失敗：組員版本沒通過測試，已自動還原成原本的版本。")
        print("把上面的 FAIL / error 訊息截圖給組員修正即可。")
        return 1

    for rel in sorted(r for r in files if r.startswith("programs/")):   # 4. 跑組員的程式
        print(f"\n===== {rel} =====")
        subprocess.run([str(ROOT / "build" / "minipc.exe"), "--run", str(ROOT / rel).replace(".mpc", ".bin")])
    print(f"\n整合成功！舊版本備份在 {backup.relative_to(ROOT) if backup.exists() else '（無）'}")
    print("組員筆記：teammate_NOTES.md　互動展示：build\\minipc.exe programs\\draw.bin")
    return 0


if __name__ == "__main__":
    sys.exit(main())
