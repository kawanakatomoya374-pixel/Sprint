# Command-line tool template: run with `-- --name Ann --shout` (arguments after `--` reach sys.args).
import sys

func usage():
    print("usage: cli_tool [--name NAME] [--shout]")

# parses flags into a table; unknown flags raise a ValueError
func parse(args):
    let opts = {name: "world", shout: false}
    let i = 0
    while i < len(args):
        let a = args[i]
        match a:
            case "--name":
                i += 1
                if i >= len(args):
                    throw error("ValueError", "--name needs a value")
                opts.name = args[i]
            case "--shout":
                opts.shout = true
            case _:
                throw error("ValueError", "unknown option " .. a)
        i += 1
    return opts

func main(args):
    let opts = nil
    try:
        opts = parse(args)
    catch e:
        print("error:", e.message)
        usage()
        return 2
    let msg = "hello, " .. opts.name
    print(msg.upper() if opts.shout else msg)  # TODO: your program
    return 0

print(main(sys.args))
print(main(["--name", "Ann", "--shout"]))
print(main(["--bogus"]))
