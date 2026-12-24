import textkit
import datecal

print(textkit.render("Hi {{ user.name }}, you have {{n}} items", {user: {name: "Ann"}, n: 3}))
print(textkit.diff_text("a\nb\nc\nd", "a\nc\nd\ne"))
print(textkit.wrap("the quick brown fox jumps over the lazy dog", 12))
try:
    textkit.render("{{ x }}", {})
catch e:
    print(e.kind)

print(datecal.to_days([1970, 1, 1]), datecal.to_days([2000, 3, 1]), datecal.from_days(19000))
print(datecal.weekday([2024, 2, 29]), datecal.add_days([2024, 2, 28], 2), datecal.add_months([2024, 1, 31], 1))
print(datecal.diff_days([2025, 1, 1], [2024, 1, 1]), datecal.iso([2024, 3, 5]), datecal.parse_iso("1999-12-31"))
print(datecal.is_leap(1900), datecal.is_leap(2000), datecal.valid([2023, 2, 29]))
