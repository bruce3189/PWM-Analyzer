from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
PWM = (ROOT / "01_STM32固件").is_dir()
FW = ROOT / ("01_STM32固件" if PWM else "controller-spl")


def run(file, *args):
    print(">", file.relative_to(ROOT), *args, flush=True)
    subprocess.run([sys.executable, str(file), *args], cwd=file.parent.parent, check=True)


if __name__ == "__main__":
    if sys.argv[1:] not in ([], ["--arm"]):
        sys.exit("Usage: python check.py [--arm]")
    if PWM:
        run(ROOT / "03_测试与数据分析/uart.py", "--test")
    else:
        run(ROOT / "evidence/verify.py")
        run(ROOT / "pi-benchmark/verify.py")
    if "--arm" in sys.argv:
        run(FW / "tools/build.py", "--test")
        run(FW / "tools/run_arm_tests.py")
        run(FW / "tools/build.py")
        if PWM:
            run(FW / "tools/check_capture.py")
