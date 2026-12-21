#!/usr/bin/env python3
# Prints each book's expected pay per call and per book, read out of src/book_sim.cpp, and how its
# price compares with what the category's earlier books pay. A model of the averages only: it
# knows nothing about lines, the autodialer, the corp's fines or how long a call takes.
#   python3 -I tools/book_economy.py
import os, re

src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "book_sim.cpp")).read()
pat = (r'\{\.name = "([^"]+)", \.category = (\d), \.entries = (\d+), \.dudPercent = (\d+), \.pickupPercent = (\d+),'
       r' \.salePercent = (\d+),\s*\.fee = (\d+), \.bonus = (\d+), \.price = (\d+), \.unlockAfter = (\d+)\}')
earned = {}
for name, cat, n, dud, pick, sale, fee, bonus, price, _ in re.findall(pat, src):
    cat, n, dud, pick, sale, fee, bonus, price = map(int, (cat, n, dud, pick, sale, fee, bonus, price))
    per_call = (1 - dud / 100) * (fee + pick / 100 * sale / 100 * bonus)
    before = earned.get(cat, 0)
    ratio = f"{price / before:4.2f}" if before else "   -"
    print(f"{name:20s} floor {cat}  {n:2d} numbers  ${per_call:6.1f}/call  ${n * per_call:6.0f}/book  "
          f"price {price:5d}  price/earlier {ratio}")
    earned[cat] = before + n * per_call
