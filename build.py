"""Build with the Arm GNU toolchain; pass --flash to program a NUCLEO-G0B1RE through OpenOCD."""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
(ROOT / "build").mkdir(exist_ok=True)
sources = [f"src/{n}.c" for n in ("startup", "rtos", "main")]
subprocess.run(["arm-none-eabi-gcc", "-mcpu=cortex-m0plus", "-mthumb", "-Os", "-g", "-Wall", "-Wextra", "-Werror",
                "-ffreestanding", "-ffunction-sections", "-fdata-sections", "--specs=nano.specs", "-nostartfiles",
                "-Wl,--gc-sections", "-T", "stm32g0b1.ld", *sources, "-o", "build/rtos.elf"], cwd=ROOT, check=True)
subprocess.run(["arm-none-eabi-size", "build/rtos.elf"], cwd=ROOT, check=True)
if "--flash" in sys.argv:
    subprocess.run(["openocd", "-f", "interface/stlink.cfg", "-f", "target/stm32g0x.cfg",
                    "-c", "program build/rtos.elf verify reset exit"], cwd=ROOT, check=True)
