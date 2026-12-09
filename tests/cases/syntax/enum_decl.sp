enum Color:
    Red
    Green
    Blue = 10
    Alpha
print(Color.Red, Color.Green, Color.Blue, Color.Alpha)
func name_of(c):
    match c:
        case 0:
            return "red"
        case _:
            return "other"
print(name_of(Color.Red), name_of(Color.Blue))
export enum Mode:
    A = -1
    B
print(Mode.A, Mode.B)
let enum = 3
print(enum)
