# clockfmt: the taskbar clock from a [year, month, day, hour, minute, second] reading: a UTC offset in whole hours and a 24-hour or 12-hour face.
func pad2(n):
    return ("0" .. to_string(n)) if n < 10 else to_string(n)

# the hour after adding the offset (always 0..23)
export func local_hour(hour, offset):
    return (((hour + offset) % 24) + 24) % 24

# "08:05" (24-hour) or "8:05 AM" (12-hour)
export func clock(t, offset = 0, h24 = true):
    let h = local_hour(t[3], offset)
    if h24:
        return pad2(h) .. ":" .. pad2(t[4])
    let h12 = h % 12
    if h12 == 0:
        h12 = 12
    return to_string(h12) .. ":" .. pad2(t[4]) .. (" AM" if h < 12 else " PM")
