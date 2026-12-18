# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""Prints the accessibility tree of a running app: python3 -m reeframe_e2e.dump <pid>"""

import sys

from reeframe_e2e.atspi import App

if __name__ == "__main__":
    app = App(int(sys.argv[1]))
    print(app.dump(showing_only="--all" not in sys.argv))
