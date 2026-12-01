#!/usr/bin/env python3
"""A frozen (DYNAMITE FLASH) enemy must keep counting down its hit window.
The freeze branch of enemies_update `continue`s before the normal hurt_timer
decrement, so the first hit made the enemy intangible until the freeze ended
(MAGE BOT: one hit, then no damage)."""
import re, sys, os
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
s = open(os.path.join(R, "src/enemy.c")).read()
i = s.index("if (freeze_on && d->weak[freeze_wpn]) {")
j = s.index("continue;", i)
if "hurt_timer--" not in s[i:j]:
    print("FAIL: frozen branch does not decrement hurt_timer"); sys.exit(1)
print("ok")
