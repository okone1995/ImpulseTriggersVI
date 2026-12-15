# Third-party notices

ImpulseTriggersVI is GPL-3.0-or-later. It contains or adapts the following
third-party components.

## gta6master

The native-handler scanner and call context in `src/native_invoker.*` and the
pattern scanner in `src/process_memory.*` are adapted from the gta6master
project (https://github.com/oakboat/gta6master, MIT License).

```
MIT License

Copyright (c) 2026 gta6master contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## DriveLab

The read-only wheel-memory layout, signature checks and wheel-slip
decode/classification logic in `src/wheel_telemetry.*` and
`src/wheel_logic.*` are adapted from DriveLab
(https://codefloe.com/eswrg1243124srg/DriveLab, MIT License).

```
MIT License

Copyright (c) 2026 DriveLab contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## MinHook

`third_party/minhook/` contains MinHook, Copyright (C) 2009-2017 Tsuda Kageyu,
and the Hacker Disassembler Engine portions, Copyright (c) 2008-2009
Vyacheslav Patkov. Both are distributed under the BSD 2-Clause license. The
full text is in `third_party/minhook/LICENSE.txt`.

## SDL3

The Xbox GIP rumble report layout used during development was derived from
SDL's HIDAPI Xbox driver (SDL3, zlib License, https://github.com/libsdl-org/SDL).
No SDL source code is included in this project; the final mod writes rumble
through Windows.GameInput.

## Windows.GameInput

GameInput is a Microsoft API and is used through the Windows SDK header and
`gameinput.lib`. No Microsoft binaries are redistributed by this project.
