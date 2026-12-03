# Open Animation Replacer API

The conditions half of OAR's plugin API, copied from
https://github.com/ersh1/OpenAnimationReplacer/tree/main/src/API at
f4e7688b065175aff70aa523073857911e15aca3, as its header says to ("Copy this
file into your own project"). GPL-3.0 with the modding exception
(COPYING, EXCEPTIONS): code that links to it is not made GPL by that.

One change, in `OpenAnimationReplacerAPI-Conditions.cpp`: the DLL lookup
uses CommonLibSSE-NG's `REX::W32::GetModuleHandleA` / `GetProcAddress`, the
plugin including no `<Windows.h>` and being built with UNICODE, and returns
nothing at once when OAR is not loaded.

Used by src/game/OarCondition.cpp. Nothing is linked: the API is found in
OpenAnimationReplacer.dll at run time, and is simply absent without it.
