# Third-party notices

ChatterGram is licensed under the MIT License (see `LICENSE`). It includes or
links against the following software, which keeps its own licence.

## Rattlegram COFDM modem (0BSD)

The modem headers in `dsp/` (copied from Rattlegram's `app/src/main/cpp`) are compiled into ChatterGram.
Source: https://github.com/aicodix/rattlegram

    Copyright (C) 2022 by Ahmet Inan <inan@aicodix.de>

    Permission to use, copy, modify, and/or distribute this software for any
    purpose with or without fee is hereby granted.

    THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
    WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
    MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
    SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
    WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
    ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR
    IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

## miniaudio (Unlicense or MIT No Attribution)

Audio input and output. Version 0.11.21, https://github.com/mackron/miniaudio
by David Reid, available under either the Unlicense (public domain) or MIT
No Attribution; ChatterGram uses it under MIT No Attribution:

    Copyright 2023 David Reid

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to
    deal in the Software without restriction, including without limitation the
    rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
    sell copies of the Software, and to permit persons to whom the Software is
    furnished to do so.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
    FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
    DEALINGS IN THE SOFTWARE.

## Qt (LGPL-3.0)

The graphical application uses the Qt toolkit (Qt Core, Gui, Widgets and,
where available, Positioning),
Copyright (C) The Qt Company Ltd. and other contributors, under the GNU
Lesser General Public License version 3:
https://www.gnu.org/licenses/lgpl-3.0.html

Qt is linked dynamically, so it can be replaced with a compatible build of
your own. Qt source code is available at https://download.qt.io/ and
https://code.qt.io/. Help → About Qt in ChatterGram shows the Qt version in use.
