#!/bin/bash
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# The same as "python3 try.py" with the same words behind it. try.py says what it can do: python3 try.py --help
exec python3 "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/try.py" "$@"
