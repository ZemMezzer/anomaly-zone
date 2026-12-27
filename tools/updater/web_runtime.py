"""Exact runtime shared by the Steam packager and verification step."""
from pathlib import Path

ROOT = Path("_build/zoneos/Release")
FILES = """NomadsWeb.exe libcef.dll chrome_elf.dll d3dcompiler_47.dll dxcompiler.dll dxil.dll
libEGL.dll libGLESv2.dll vk_swiftshader.dll vk_swiftshader_icd.json vulkan-1.dll
v8_context_snapshot.bin chrome_100_percent.pak chrome_200_percent.pak icudtl.dat
resources.pak LICENSE.txt""".split()
FILES += ["locales/" + lang + suffix + ".pak" for lang in ("en-US", "ru")
          for suffix in ("", "_FEMININE", "_MASCULINE", "_NEUTER")]
WEB = {"bin/webui/" + name: ROOT / name for name in FILES}
CEF = "bin/webui/libcef.dll"


def runtime_files():
    for path, src in WEB.items():
        if not 0 < src.stat().st_size <= (320_000_000 if path == CEF else 64_000_000):
            raise ValueError(f"Invalid WebUI file {src}")
        yield path, path, src.read_bytes()
