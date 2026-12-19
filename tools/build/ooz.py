"""Build the local IoStore decoder used only during the shader bake."""
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def build(out: Path, target: str = "linux") -> None:
    out.mkdir(exist_ok=True, parents=True)
    windows = target == "windows"
    compiler = ROOT / "build/win/llvm-mingw/bin/x86_64-w64-mingw32-clang++" if windows else "clang++"
    output = out / ("ooz.dll" if windows else "libooz.so")
    flags = ["-Wl,--export-all-symbols", "-static"] if windows else ["-fPIC", "-nostdlib++", "-Wl,-z,defs"]
    sources = sorted((ROOT / "third_party/ooz").glob("*.cpp"))
    subprocess.run([compiler, "-fms-extensions", "-fno-strict-aliasing", "-O2", "-msse4.2",
                    "-shared", *flags, *sources, "-o", output], check=True)


if __name__ == "__main__":
    build(ROOT / "build")
