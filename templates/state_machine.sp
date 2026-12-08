# State machine template: one transition function written as a match over [state, event].
func step(state, event):
    match [state, event]:
        case ["idle", "start"]:
            return "running"
        case ["running", "pause"]:
            return "paused"
        case ["paused", "start"]:
            return "running"
        case ["running", "stop"]:
            return "idle"
        case ["paused", "stop"]:
            return "idle"
        case _:
            return state  # TODO: ignore or reject unknown events

let s = "idle"
for ev in ["start", "pause", "bogus", "start", "stop"]:
    let next = step(s, ev)
    print(s, "--" .. ev .. "-->", next)
    s = next
