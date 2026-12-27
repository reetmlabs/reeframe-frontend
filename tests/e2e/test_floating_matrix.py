# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from reeframe_e2e.atspi import press_keys


def test_the_matrix_floats_into_its_own_window_and_docks_back(signed_in):
    app = signed_in
    press_keys("ctrl+shift+d")
    app.find("label", "is in its own window.", contains=True)
    bar = app.find("tool bar", "Floating matrix")
    app.find("push button", "Dock back", within=bar).click()
    app.wait_until(lambda: not app.exists("label", "is in its own window.", contains=True),
                   message="the matrix is back in Live")
