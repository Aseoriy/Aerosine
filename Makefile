# Kerosene - build Kerosene.asi on Linux (or macOS): the same Windows DLL build.bat makes, with clang-cl and lld-link.
#
#   make              build build-linux/Kerosene.asi
#   make LAB=1        a developer build with the lab in it (src/lab.cpp; build.bat lab). Never ship it.
#   make clean        remove build-linux/ (only that: build/ is build.bat's, with ViceHook.dll and the release files)
#   make check        build, then check the result the way release.bat does (no lab, the version marker)
#
# Needs: clang (clang-cl), lld (lld-link) and llvm-rc / llvm-lib, LLVM 17 or newer (apt install clang lld llvm), curl and unzip, and
# Microsoft's C++ runtime and Windows SDK headers and libraries, which xwin downloads (github.com/Jake-Shadle/xwin;
# downloading them means accepting Microsoft's license terms):
#   xwin --accept-license --arch x86_64 --manifest-version 16 splat --output ~/.xwin   (or .xwin in this folder)
# --manifest-version 16 takes Visual Studio 2019's runtime (14.29) and SDK 10.0.22621. In December 2026 xwin (0.6.5 and
# 0.7.0) stops on Visual Studio 2022's own list ("unable to find x86_64 headers for Win11SDK_10.0.26100"); try it
# without the option once xwin handles that list again. Checked: clang 18 and that SDK build a Kerosene.asi with the
# same imports as build.bat's (no runtime DLL), the version info, no lab, the same bytes on every build.
# Set XWIN to the folder if it's somewhere else (xwin splat's own layout, with or without the SDK version folder).
#
# It builds what build.bat builds, with the same switches: C++17, /O2, /EHsc, the static runtime (/MT: nothing to
# install beside Kerosene.asi), /utf-8, /Brepro, no UNICODE, the version info from src/Kerosene.rc, linked against
# ViceHook.lib (made from sdk/vicehook/ViceHook.def when the SDK has none). The result runs on Windows and under
# Wine and Proton alike; release.bat (Windows) still makes the release zips.
#
# Based on saucecode's pull request #118 (github.com/saucecode), 0.12.1.

# ---- Tools and folders ---------------------------------------------------------------------------------------
find_tool = $(firstword $(shell for t in $(1) $(addprefix $(1)-,20 19 18 17); do command -v $$t && break; done 2>/dev/null))
CLANG_CL  ?= $(call find_tool,clang-cl)
LLD_LINK  ?= $(call find_tool,lld-link)
LLVM_RC   ?= $(call find_tool,llvm-rc)
LLVM_LIB  ?= $(call find_tool,llvm-lib)
XWIN      ?= $(firstword $(wildcard $(CURDIR)/.xwin $(HOME)/.xwin $(HOME)/.cache/xwin/splat))
VICEHOOK_SDK ?= $(CURDIR)/sdk/vicehook
OUT       := build-linux
ASI       := $(OUT)/Kerosene.asi

# ---- The Microsoft headers and libraries (xwin splat's layout) ----------------------------------------------------
# crt/include, crt/lib/x86_64, sdk/include[/<version>]/{ucrt,um,shared}, sdk/lib[/<version>]/{ucrt,um}/x86_64
ifneq ($(wildcard $(XWIN)/crt/include),)
  CRT_INC  := $(XWIN)/crt/include
  CRT_LIB  := $(XWIN)/crt/lib/x86_64
  SDK_VER  := $(lastword $(sort $(notdir $(wildcard $(XWIN)/sdk/include/10.*))))
  SDK_INC  := $(if $(SDK_VER),$(XWIN)/sdk/include/$(SDK_VER),$(XWIN)/sdk/include)
  SDK_LIBV := $(if $(wildcard $(XWIN)/sdk/lib/$(SDK_VER)),$(XWIN)/sdk/lib/$(SDK_VER),$(XWIN)/sdk/lib)
  UCRT_LIB := $(SDK_LIBV)/ucrt/x86_64
  UM_LIB   := $(SDK_LIBV)/um/x86_64
endif

# ViceHook.lib: the SDK's own if it has one, otherwise made from its export list (build.bat's rule).
VHLIBDIR := $(firstword $(patsubst %/ViceHook.lib,%,$(wildcard $(VICEHOOK_SDK)/ViceHook.lib $(VICEHOOK_SDK)/lib/ViceHook.lib)))
ifeq ($(VHLIBDIR),)
  VHLIBDIR := $(OUT)
  VHLIB    := $(OUT)/ViceHook.lib
endif

# ---- Switches: build.bat's ------------------------------------------------------------------------------------------
# cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS [/DKEROSENE_LAB] /I<sdk>\inc /Isrc
LAB_FLAG := $(if $(filter 1 yes true,$(LAB)),/DKEROSENE_LAB)
CXXFLAGS := /nologo /std:c++17 /O2 /EHsc /MT /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS $(LAB_FLAG) \
            --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.40 \
            -imsvc "$(CRT_INC)" -imsvc "$(SDK_INC)/ucrt" -imsvc "$(SDK_INC)/um" -imsvc "$(SDK_INC)/shared" \
            /I"$(VICEHOOK_SDK)/inc" /Isrc \
            -Wno-microsoft-include -Wno-pragma-pack -Wno-nonportable-include-path -Wno-unknown-pragmas \
            $(EXTRA_CXXFLAGS)
LDFLAGS  := /nologo /dll /machine:x64 /Brepro \
            /libpath:"$(CRT_LIB)" /libpath:"$(UCRT_LIB)" /libpath:"$(UM_LIB)" /libpath:"$(VHLIBDIR)" \
            ViceHook.lib user32.lib gdi32.lib $(EXTRA_LDFLAGS)

SRCS := $(sort $(wildcard src/*.cpp))
OBJS := $(patsubst src/%.cpp,$(OUT)/obj/%.obj,$(SRCS))
# The hooks inside the game (src/*/*.cpp: Drivetrain & Sound, the Here menus) use SafetyHook 0.7.0, which needs C++23 (Microsoft's headers
# with <expected>: Visual Studio 2022's). The same pinned, hash-checked release as tools/get_safetyhook.cmd; put the zip in build/ to build offline.
SH      := $(OUT)/safetyhook-0.7.0
SH_ZIP  := build/safetyhook-amalgamated-zydis.zip
SH_URL  := https://github.com/cursey/safetyhook/releases/download/v0.7.0/safetyhook-amalgamated-zydis.zip
SH_HASH := 505d4c07ec1c5b94a17f3906ca86afbe1264e738d8becaa244866694c6200c2c
HOOK_SRCS := $(sort $(wildcard src/*/*.cpp))
HOOK_OBJS := $(patsubst src/%.cpp,$(OUT)/obj/%.obj,$(HOOK_SRCS))
SH_OBJS   := $(SH)/safetyhook.obj $(SH)/Zydis.obj
CXX23FLAGS = $(filter-out /std:c++17,$(CXXFLAGS)) /std:c++latest /I"$(SH)"
DEPS := $(OBJS:.obj=.d) $(HOOK_OBJS:.obj=.d)
# A lab build and a release build never share objects (KEROSENE_LAB changes them).
STAMP := $(OUT)/obj/.flags-$(if $(LAB_FLAG),lab,release)

.PHONY: all clean check tools
.DELETE_ON_ERROR:

all: $(ASI)
	@echo
	@echo "Built $(ASI)$(if $(LAB_FLAG), WITH THE DEVELOPER LAB (not for release))"
	@echo "To play it: copy $(ASI), and the contents of data/ as a folder named Kerosene, into your mods folder"
	@echo "next to ViceHook.dll (under Wine or Proton too). release.bat (Windows) makes the release zips."

tools:
	@test -n "$(CLANG_CL)" || { echo "clang-cl not found: install clang (LLVM 17 or newer), or set CLANG_CL."; exit 1; }
	@test -n "$(LLD_LINK)" || { echo "lld-link not found: install lld, or set LLD_LINK."; exit 1; }
	@test -n "$(LLVM_RC)" || { echo "llvm-rc not found: install llvm, or set LLVM_RC."; exit 1; }
	@test -n "$(CRT_INC)" || { echo "Microsoft's C++ runtime and Windows SDK weren't found (XWIN=$(XWIN))."; \
	  echo "Get them with xwin (github.com/Jake-Shadle/xwin; this accepts Microsoft's license terms):"; \
	  echo "  xwin --accept-license --arch x86_64 --manifest-version 16 splat --output ~/.xwin"; \
	  echo "or set XWIN to the folder you put them in."; exit 1; }
	@test -f "$(VICEHOOK_SDK)/inc/natives.h" || { echo "The ViceHook SDK isn't at $(VICEHOOK_SDK) (no inc/natives.h). Set VICEHOOK_SDK."; exit 1; }

$(OUT)/obj: | tools
	@mkdir -p $@

$(STAMP): | $(OUT)/obj
	@rm -f $(OUT)/obj/.flags-* $(OUT)/obj/*.obj $(OUT)/obj/*/*.obj
	@touch $@

$(OUT)/obj/%.obj: src/%.cpp $(STAMP) | $(OUT)/obj
	@echo "  $<"
	@"$(CLANG_CL)" $(CXXFLAGS) /clang:-MMD /clang:-MF$(OUT)/obj/$*.d /clang:-MT$@ /c "$<" /Fo"$@"

$(SH)/safetyhook.hpp: | $(OUT)/obj
	@mkdir -p build "$(SH)"
	@test -f "$(SH_ZIP)" || curl -fL -o "$(SH_ZIP)" "$(SH_URL)"
	@echo "$(SH_HASH)  $(SH_ZIP)" | sha256sum -c - || { echo "$(SH_ZIP) isn't the pinned SafetyHook 0.7.0."; exit 1; }
	@unzip -o -q "$(SH_ZIP)" -d "$(SH)" && touch "$@"

$(SH)/safetyhook.obj: $(SH)/safetyhook.hpp $(STAMP)
	@"$(CLANG_CL)" $(CXX23FLAGS) -w /c "$(SH)/safetyhook.cpp" /Fo"$@"

$(SH)/Zydis.obj: $(SH)/safetyhook.hpp $(STAMP)
	@"$(CLANG_CL)" $(filter-out /std:c++17 /EHsc,$(CXXFLAGS)) -w /TC /I"$(SH)" /c "$(SH)/Zydis.c" /Fo"$@"

$(HOOK_OBJS): $(OUT)/obj/%.obj: src/%.cpp $(STAMP) $(SH)/safetyhook.hpp | $(OUT)/obj
	@echo "  $<"
	@mkdir -p "$(dir $@)"
	@"$(CLANG_CL)" $(CXX23FLAGS) /clang:-MMD /clang:-MF$(OUT)/obj/$*.d /clang:-MT$@ /c "$<" /Fo"$@"

$(OUT)/ViceHook.lib: $(VICEHOOK_SDK)/ViceHook.def | $(OUT)/obj
	@test -n "$(LLVM_LIB)" || { echo "llvm-lib not found: install llvm, or set LLVM_LIB."; exit 1; }
	@"$(LLVM_LIB)" /nologo /machine:x64 /def:"$<" /out:"$@"

# The version info (src/Kerosene.rc, from src/version.h), as build.bat's rc.exe step.
$(OUT)/Kerosene.res: src/Kerosene.rc src/version.h $(wildcard src/npcclothes/*.bin) | $(OUT)/obj
	@"$(LLVM_RC)" /nologo /I src /I "$(SDK_INC)/um" /I "$(SDK_INC)/shared" /I "$(CRT_INC)" /FO "$@" "$<"

$(ASI): $(OBJS) $(HOOK_OBJS) $(SH_OBJS) $(OUT)/Kerosene.res $(VHLIB) | tools
	@"$(LLD_LINK)" $(LDFLAGS) /out:"$@" $(OBJS) $(HOOK_OBJS) $(SH_OBJS) $(OUT)/Kerosene.res
	@rm -f $(OUT)/Kerosene.lib $(OUT)/Kerosene.exp

# release.bat's checks on the result: no developer lab (its screen capture and key presses), and the version marker
# update.sh and update.bat read.
check: all
	@if [ -z "$(LAB_FLAG)" ]; then for f in SendInput PrintWindow StretchBlt; do \
	  if LC_ALL=C grep -a -q "$$f" $(ASI); then echo "$(ASI) imports $$f: it has the developer lab in it."; exit 1; fi; done; \
	  echo "No developer lab in $(ASI)."; fi
	@v=$$(sed -n 's/.*KEROSENE_VERSION_STRING[[:space:]]*"\([^"]*\)".*/\1/p' src/version.h | head -n 1); \
	  LC_ALL=C grep -a -q "KEROSENE-VERSION:$$v:" $(ASI) || { echo "$(ASI) has no KEROSENE-VERSION:$$v: marker."; exit 1; }; \
	  echo "Version marker: $$v."

clean:
	rm -rf -- "$(OUT)"

-include $(DEPS)
