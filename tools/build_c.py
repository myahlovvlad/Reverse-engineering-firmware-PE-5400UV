"""Locate a native C compiler and build a PE-5400UV host component."""

import os
from pathlib import Path
import shutil
import subprocess


ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"


def compiler_environment():
    env = os.environ.copy()
    compiler = env.get("CC")
    if not compiler and os.name == "nt":
        compiler = shutil.which("cl")
        installer = Path(env.get("ProgramFiles(x86)", "C:/Program Files (x86)"))
        vswhere = installer / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not compiler and vswhere.is_file():
            install = subprocess.check_output(
                [str(vswhere), "-latest", "-products", "*", "-requires",
                 "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"],
                text=True,
            ).strip()
            if install:
                vcvars = Path(install) / "VC/Auxiliary/Build/vcvars64.bat"
                env["PATH"] = os.pathsep.join((str(vswhere.parent), env["PATH"]))
                setup = subprocess.check_output(f'cmd.exe /d /s /c ""{vcvars}" >nul && set"', env=env)
                for line in setup.decode("mbcs").splitlines():
                    key, separator, value = line.partition("=")
                    if separator and key:
                        env[key.upper()] = value
                compiler = shutil.which("cl", path=env["PATH"])
    compiler = compiler or shutil.which("gcc")
    if not compiler:
        raise SystemExit("Install MSVC or GCC, or set CC to a compatible C compiler")
    return compiler, env


def build(output, inputs, include_dirs=(), *, shared=False, math=False):
    compiler, env = compiler_environment()
    output.parent.mkdir(parents=True, exist_ok=True)
    sources = list(map(str, inputs))
    if Path(compiler).stem.lower() in {"cl", "clang-cl"}:
        flags = ["/nologo", "/O2", "/std:c11"]
        if shared:
            flags.append("/LD")
        command = [compiler, *flags, *(f"/I{path}" for path in include_dirs),
                   *sources, "/link", f"/OUT:{output}"]
    else:
        flags = ["-O2", "-std=c11"]
        if shared:
            flags.append("-shared")
            if os.name != "nt":
                flags.append("-fPIC")
        command = [compiler, *flags, *(f"-I{path}" for path in include_dirs), *sources, "-o", str(output)]
        if math:
            command.append("-lm")
    subprocess.run(command, cwd=output.parent, env=env, check=True)
    return output
