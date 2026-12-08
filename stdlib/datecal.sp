# datecal: proleptic Gregorian calendar arithmetic on whole days (no time zones, no clock access).
# A date is [year, month, day]; a day number counts days since 1970-01-01.

export func is_leap(y):
    return (y % 4 == 0 and y % 100 != 0) or y % 400 == 0

export func days_in_month(y, m):
    if m == 2:
        return 29 if is_leap(y) else 28
    return 30 if m == 4 or m == 6 or m == 9 or m == 11 else 31

export func valid(d):
    return d[1] >= 1 and d[1] <= 12 and d[2] >= 1 and d[2] <= days_in_month(d[0], d[1])

# days since 1970-01-01 (Howard Hinnant's civil-from-days algorithm, inverted)
export func to_days(d):
    if not valid(d):
        throw error("ValueError", "invalid date")
    let y = d[0]
    let m = d[1]
    if m <= 2:
        y -= 1
    let era = y // 400
    let yoe = y - era * 400
    let mp = (m + 9) % 12
    let doy = (153 * mp + 2) // 5 + d[2] - 1
    let doe = yoe * 365 + yoe // 4 - yoe // 100 + doy
    return era * 146097 + doe - 719468

export func from_days(n):
    let z = n + 719468
    let era = z // 146097
    let doe = z - era * 146097
    let yoe = (doe - doe // 1460 + doe // 36524 - doe // 146096) // 365
    let y = yoe + era * 400
    let doy = doe - (365 * yoe + yoe // 4 - yoe // 100)
    let mp = (5 * doy + 2) // 153
    let d = doy - (153 * mp + 2) // 5 + 1
    let m = mp + 3 if mp < 10 else mp - 9
    return [y + 1 if m <= 2 else y, m, d]

# 0 = Monday .. 6 = Sunday
export func weekday(d):
    return (to_days(d) + 3) % 7

export func add_days(d, n):
    return from_days(to_days(d) + n)

export func diff_days(a, b):
    return to_days(a) - to_days(b)

# adds months, clamping the day to the end of the target month
export func add_months(d, n):
    let idx = d[0] * 12 + (d[1] - 1) + n
    let y = idx // 12
    let m = idx % 12 + 1
    let dd = d[2]
    let dim = days_in_month(y, m)
    return [y, m, dd if dd < dim else dim]

export func iso(d):
    let m = ("0" .. to_string(d[1])) if d[1] < 10 else to_string(d[1])
    let dd = ("0" .. to_string(d[2])) if d[2] < 10 else to_string(d[2])
    return to_string(d[0]) .. "-" .. m .. "-" .. dd

export func parse_iso(s):
    let p = s.split("-")
    if len(p) != 3:
        throw error("ValueError", "expected YYYY-MM-DD")
    let d = [to_int(p[0]), to_int(p[1]), to_int(p[2])]
    if not valid(d):
        throw error("ValueError", "invalid date")
    return d
