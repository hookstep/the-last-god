#!/bin/zsh
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# macOS has no timeout(1): Tools/with-timeout.sh <seconds> <cmd...> runs cmd, TERM then KILL after <seconds>
secs=$1; shift
"$@" &
pid=$!
( sleep $secs; kill -TERM $pid 2>/dev/null; sleep 5; kill -KILL $pid 2>/dev/null ) &
watcher=$!
wait $pid; rc=$?
kill $watcher 2>/dev/null
exit $rc
