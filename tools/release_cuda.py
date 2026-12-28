#!/usr/bin/env python3
"""Cross-platform (Windows & Linux) CUDA build, test, package, and GitHub release uploader."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import hashlib
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import zipfile
from pathlib import Path
from typing import Callable

ROOT = Path(__file__).resolve().parents[1]
JUCE_VERSION = "9.0.7"
JUCE_COMMIT = "ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a"
DOCS_TO_SHIP = ("LICENSE", "THIRD_PARTY_NOTICES", "README.md", "docs/presets.md")


def run(cmd: list[str], *, cwd: Path = ROOT, capture: bool = False) -> subprocess.CompletedProcess[str]:
    print("+", " ".join(cmd), flush=True)
    return subprocess.run(cmd, cwd=cwd, check=True, text=True, capture_output=capture)


def require_tool(name: str) -> str:
    path = shutil.which(name)
    if not path:
        raise SystemExit(f"Required tool not found on PATH: {name}")
    return path


def parse_major(text: str, pattern: str) -> int | None:
    match = re.search(pattern, text)
    return int(match.group(1)) if match else None


def check_linux_preflight(host_compiler: str, skip_tests: bool) -> None:
    require_tool("ninja")
    if not skip_tests:
        require_tool("xvfb-run")
    pkg_config = shutil.which("pkg-config")
    has_xi = (
        pkg_config is not None
        and subprocess.run([pkg_config, "--exists", "xi"], capture_output=True).returncode == 0
    ) or Path("/usr/include/X11/extensions/XInput2.h").is_file()
    if not has_xi:
        raise SystemExit(
            "Missing XInput2 development library (xi / X11/extensions/XInput2.h). "
            "Install it with: sudo apt-get install -y libxi-dev libgtk-3-dev"
        )
    if host_compiler:
        return
    nvcc_out = subprocess.run(["nvcc", "--version"], text=True, capture_output=True).stdout
    gxx = shutil.which("g++")
    if not gxx:
        return
    gxx_out = subprocess.run([gxx, "-dumpversion"], text=True, capture_output=True).stdout.strip()
    nvcc_major = parse_major(nvcc_out, r"release\s+(\d+)\.")
    gxx_major = parse_major(gxx_out, r"^(\d+)")
    if nvcc_major == 12 and gxx_major is not None and gxx_major >= 14:
        print(
            f"WARNING: nvcc {nvcc_major}.x with g++ {gxx_major} may fail unsupported-compiler checks. "
            "Pass --host-compiler g++-13 (or install CUDA 13.0) if compilation fails.",
            file=sys.stderr,
        )


def verify_juce_dir(juce_dir: Path) -> None:
    cmake_file = juce_dir / "CMakeLists.txt"
    if not cmake_file.is_file():
        raise SystemExit(
            f"JUCE {JUCE_VERSION} checkout not found at: {juce_dir}\n"
            f"Clone it with:\n"
            f"  git clone https://github.com/juce-framework/JUCE.git \"{juce_dir}\" && "
            f"git -C \"{juce_dir}\" checkout {JUCE_COMMIT}"
        )
    if f"VERSION {JUCE_VERSION}" not in cmake_file.read_text(encoding="utf-8", errors="ignore"):
        raise SystemExit(f"Expected JUCE {JUCE_VERSION} at {juce_dir} (commit {JUCE_COMMIT}).")


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def find_vst3(rel_dir: Path) -> Path:
    artefacts = rel_dir / "BoratoNT1_artefacts"
    standalone = [p for p in artefacts.rglob("Standalone") if p.is_dir()]
    if standalone:
        raise SystemExit(f"Standalone output leaked into release build ({standalone[0]}); expected BUILD_TESTING=OFF.")
    matches = [p for p in artefacts.rglob("Borato NT-1.vst3") if p.is_dir()]
    if not matches:
        raise SystemExit(f"VST3 bundle not found under {artefacts}")
    return matches[0]


def verify_vst3(vst_path: Path, expected_binary: str) -> None:
    for rel in (expected_binary, "Contents/Resources/moduleinfo.json"):
        target = vst_path / rel
        if not target.is_file():
            raise SystemExit(f"Expected VST3 file missing: {target}")


def stage_package(vst_path: Path, pkg_dir: Path) -> None:
    if pkg_dir.exists():
        shutil.rmtree(pkg_dir)
    pkg_dir.mkdir(parents=True)
    shutil.copytree(vst_path, pkg_dir / vst_path.name)
    for rel in DOCS_TO_SHIP:
        shutil.copy2(ROOT / rel, pkg_dir / Path(rel).name)


def pack_zip(pkg_dir: Path, artifact: Path) -> None:
    if artifact.exists():
        artifact.unlink()
    with zipfile.ZipFile(artifact, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for file in sorted(p for p in pkg_dir.rglob("*") if p.is_file()):
            zf.write(file, file.relative_to(pkg_dir).as_posix())
    with zipfile.ZipFile(artifact, "r") as zf:
        bad = zf.testzip()
        if bad is not None:
            raise SystemExit(f"Corrupt ZIP member: {bad}")


def pack_tar_gz(pkg_dir: Path, artifact: Path) -> None:
    if artifact.exists():
        artifact.unlink()
    with tarfile.open(artifact, "w:gz") as tf:
        for entry in sorted(pkg_dir.iterdir()):
            tf.add(entry, arcname=entry.name)
    with tarfile.open(artifact, "r:gz") as tf:
        names = tf.getnames()
        if not any(n.endswith("moduleinfo.json") for n in names):
            raise SystemExit("Packed tar.gz is missing moduleinfo.json")


@dataclass(frozen=True)
class PlatformConfig:
    os_name: str
    os_tag: str
    test_configure: str
    test_build: str
    test_preset: str
    rel_configure: str
    rel_build: str
    rel_dir: Path
    juce_default: str
    artifact: Path
    expected_binary: str
    ctest_prefix: tuple[str, ...]
    pack: Callable[[Path, Path], None]
    preflight: Callable[[str, bool], None] | None = None


PLATFORMS: dict[str, PlatformConfig] = {
    "Windows": PlatformConfig(
        os_name="Windows",
        os_tag="win",
        test_configure="windows-cuda",
        test_build="cuda-windows-test",
        test_preset="cuda-windows",
        rel_configure="windows-cuda-release",
        rel_build="cuda-windows-release",
        rel_dir=ROOT / "build/rel-cuda-win",
        juce_default="C:/JUCE",
        artifact=ROOT / "build/Borato-NT1-VST3-Windows-x64-CUDA.zip",
        expected_binary="Contents/x86_64-win/Borato NT-1.vst3",
        ctest_prefix=(),
        pack=pack_zip,
    ),
    "Linux": PlatformConfig(
        os_name="Linux",
        os_tag="linux",
        test_configure="linux-cuda",
        test_build="cuda-linux-test",
        test_preset="cuda-linux",
        rel_configure="linux-cuda-release",
        rel_build="cuda-linux-release",
        rel_dir=ROOT / "build/rel-cuda-linux",
        juce_default=str(ROOT / "build/JUCE"),
        artifact=ROOT / "build/Borato-NT1-VST3-Linux-x64-CUDA.tar.gz",
        expected_binary="Contents/x86_64-linux/Borato NT-1.so",
        ctest_prefix=("xvfb-run", "-a"),
        pack=pack_tar_gz,
        preflight=check_linux_preflight,
    ),
}


def main() -> int:
    os_name = platform.system()
    cfg = PLATFORMS.get(os_name)
    if cfg is None:
        raise SystemExit(f"Unsupported OS for CUDA release: {os_name} (requires Windows or Linux)")

    parser = argparse.ArgumentParser(description="Build, test, package, and upload NT-1 CUDA VST3.")
    parser.add_argument("--juce-dir", default=cfg.juce_default, help=f"Path to JUCE {JUCE_VERSION} checkout")
    parser.add_argument("--cuda-arch", default="sm_89", help="CUDA SM architecture for nvcc -arch")
    parser.add_argument("--host-compiler", default="", help="Optional host C++ compiler for nvcc -ccbin")
    parser.add_argument("--jobs", type=int, default=6, help="Parallel build jobs")
    parser.add_argument("--test-timeout", type=int, default=180, help="CTest per-test timeout in seconds")
    parser.add_argument("--skip-tests", action="store_true", help="Skip test build and CTest execution")
    parser.add_argument("--tag", default="", help="GitHub release tag (e.g. v0.2.0)")
    parser.add_argument("--upload", action="store_true", help="Upload packaged archive to GitHub release via gh")
    parser.add_argument("--check-only", action="store_true", help="Validate prerequisites and exit")
    args = parser.parse_args()

    if args.upload and not args.tag:
        raise SystemExit("Specify --tag (e.g. --tag v0.2.0) when using --upload.")

    require_tool("cmake")
    require_tool("ctest")
    require_tool("nvcc")
    if args.host_compiler and not shutil.which(args.host_compiler) and not Path(args.host_compiler).exists():
        raise SystemExit(f"Configured --host-compiler not found: {args.host_compiler}")
    if cfg.preflight is not None:
        cfg.preflight(args.host_compiler, args.skip_tests)
    if args.upload:
        require_tool("gh")
        run(["gh", "auth", "status"], capture=True)

    juce_dir = Path(args.juce_dir)
    verify_juce_dir(juce_dir)

    print(
        f"CUDA preflight OK ({cfg.os_name}): JUCE={juce_dir}, Arch={args.cuda_arch}, "
        f"Artifact={cfg.artifact.name}"
    )
    if args.check_only:
        return 0

    resolved_host = (shutil.which(args.host_compiler) or args.host_compiler) if args.host_compiler else ""
    cmake_overrides = [
        f"-DJUCE_DIR={juce_dir}",
        f"-DNT1_CUDA_ARCH={args.cuda_arch}",
        f"-DNT1_CUDA_HOST_COMPILER={resolved_host}",
    ]

    # 1. Test build + CTest
    if not args.skip_tests:
        run(["cmake", "--preset", cfg.test_configure, *cmake_overrides])
        run(["cmake", "--build", "--preset", cfg.test_build, "--parallel", str(args.jobs)])
        ctest_cmd = [
            *cfg.ctest_prefix,
            "ctest",
            "--preset",
            cfg.test_preset,
            "--output-on-failure",
            "--no-tests=error",
            "--timeout",
            str(args.test_timeout),
        ]
        run(ctest_cmd)

    # 2. Clean release build (BUILD_TESTING=OFF)
    run(["cmake", "--preset", cfg.rel_configure, "--fresh", *cmake_overrides])
    run(["cmake", "--build", "--preset", cfg.rel_build, "--parallel", str(args.jobs)])

    vst_path = find_vst3(cfg.rel_dir)
    verify_vst3(vst_path, cfg.expected_binary)

    # 3. Stage & package matching .github/workflows/release.yml
    pkg_dir = ROOT / f"build/pkg-cuda-{cfg.os_tag}"
    stage_package(vst_path, pkg_dir)
    cfg.pack(pkg_dir, cfg.artifact)

    print(f"Packaged: {cfg.artifact}")
    print(f"SHA256:   {sha256_file(cfg.artifact)}")

    # 4. Optional upload via gh
    if args.upload:
        run(["gh", "release", "upload", args.tag, str(cfg.artifact), "--clobber"])
        print(f"Uploaded {cfg.artifact.name} to release {args.tag}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
