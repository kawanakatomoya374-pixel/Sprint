# ---- love.thread: threads take turns in the program's own thread. One runs until it waits for a channel, sleeps, looks into an empty channel or has
# had 4 ms at some call to a channel; the others go on between frames, and whenever the program itself waits or finds a channel empty ------------------
const REST = ["love: a thread waits"]          # yielded by a thread that waits; passed on by the coroutines around it
const NOT_SENT = "boolean, number, string, love type, or table expected"

# one turn for every other thread; true if any of them got further
func turns():
    let any = false
    for t in threads.copy():
        if t.ready():
            any = true
            t.turn()
    return any
# waits until ready() or the time is over; false: it is over
func wait_until(ready, seconds = nil):
    let end = now() + seconds if seconds != nil else nil
    while not ready():
        if end != nil and now() >= end:
            return false
        if on_turn != nil:
            on_turn.until = ready
            on_turn.wake = end
            yield REST
        elif not turns() and not ready():       # everybody waits: for time to pass
            let next = end
            for t in threads:
                if t.wake != nil and (next == nil or t.wake < next):
                    next = t.wake
            if next == nil:
                fail("everything waits for a channel that nobody will ever fill or empty")
            if real:
                time.sleep(clamped(next - now(), 0.0, 0.01))
            else:
                clock = max2(clock, next)
    return true
# somebody looked and found nothing new: the others may have it
func give_way():
    if on_turn == nil:
        if len(threads) > 0:
            turns()
    else:
        on_turn.until = nil
        on_turn.wake = nil
        yield REST
func had_enough():
    if on_turn != nil and real and time.monotonic() - turn_from > 0.004:
        give_way()
func t_sleep(s = nil):
    need_number(s, 1, "sleep")
    if on_turn != nil or len(threads) > 0:
        wait_until(() => false, max2(s, 0.0))
    elif real and s > 0:
        time.sleep(s)
timer["sleep"] = t_sleep

# what goes through a channel: tables are copied
func sent(v, depth = 0):
    let t = type(v)
    if v == nil or t == "bool" or t == "int" or t == "float" or t == "string" or is_instance(v, Base):
        return v
    if t != "table" and t != "array" or depth > 100:
        throw NOT_SENT
    if t == "array":
        return [sent(x, depth + 1) for x in v]
    let out = {}
    for k, x in v:
        out[sent(k, depth + 1)] = sent(x, depth + 1)
    return out
func to_send(v, i, fn, what = NOT_SENT):
    try:
        return sent(v)
    catch e:
        fail(f"bad argument #{i} to '{fn}' ({what})")
export class Channel extends Base:
    let list = []
    let at = 0
    let in_ = 0
    let out = 0
    func init(self):
        self.list = []
    func getCount(self):
        let n = len(self.list) - self.at
        if n == 0:
            give_way()
            n = len(self.list) - self.at
        return n
    func add(self, v):
        self.list.append(v)
        self.in_ += 1
        return self.in_
    func take(self):
        let v = self.list[self.at]
        self.list[self.at] = nil
        self.at += 1
        if self.at > 64 and self.at * 2 > len(self.list):
            self.list = self.list.slice(self.at, len(self.list))
            self.at = 0
        self.out += 1
        return v
    func push(self, v = nil):
        let id = self.add(to_send(v, 1, "push"))
        had_enough()
        return id
    func supply(self, v = nil, timeout = nil):
        let id = self.add(to_send(v, 1, "supply"))
        return wait_until(() => self.out >= id, timeout)
    func pop(self):
        if len(self.list) == self.at:
            give_way()
        else:
            had_enough()
        return self.take() if len(self.list) > self.at else nil
    func demand(self, timeout = nil):
        return self.take() if wait_until(() => len(self.list) > self.at, timeout) else nil
    func peek(self):
        if len(self.list) == self.at:
            give_way()
        return sent(self.list[self.at]) if len(self.list) > self.at else nil
    func hasRead(self, id = nil):
        need_number(id, 1, "hasRead")
        if self.out < id:
            give_way()
        return self.out >= id
    func clear(self):
        self.list = []
        self.at = 0
        self.out = self.in_
    func performAtomic(self, f = nil, ...a):
        need_type(f, "function", 1, "performAtomic")
        return f(self, ...a)
    override func kinds(self):
        return ["Channel", "Object"]
export class Thread extends Base:
    let code = nil
    let co = nil
    let until = nil               # what it waits for
    let wake = nil                # when it goes on anyway
    let problem = nil
    func init(self, code):
        self.code = code
    func ready(self):
        return self.co != nil and (self.until == nil and self.wake == nil or self.until != nil and self.until() or self.wake != nil and now() >= self.wake)
    func turn(self):
        let before = on_turn
        on_turn = self
        self.until = nil
        self.wake = nil
        if real:
            turn_from = time.monotonic()
        let problem = nil
        try:
            coroutine.resume(self.co)
        catch e:
            problem = e
        on_turn = before
        if coroutine.status(self.co) == "dead":
            self.co = nil
            threads = [t for t in threads if t != self]
            if problem != nil:
                self.problem = problem_text(problem)
                queue.append(["threaderror", self, self.problem])
    func start(self, ...a):
        if self.co != nil:
            return false
        let args = [to_send(v, i + 1, "start", "boolean, number, string, love type, or flat table expected") for i, v in a]
        self.problem = nil
        let code = self.code
        self.co = coroutine.create(func(): run_code(code, args))
        threads.append(self)
        return true
    func wait(self):
        wait_until(() => self.co == nil)
    func isRunning(self):
        if self.co != nil:
            give_way()
        return self.co != nil
    func getError(self):
        return self.problem
    override func kinds(self):
        return ["Thread", "Object"]
class Loader:
    let text = ""
    let name = ""
    func init(self, text, name):
        self.text = text
        self.name = name
func run_code(code, args):
    let f = thread_code(code.text, code.name) if is_instance(code, Loader) else code
    f(...args)
export func set_threads(load, text, relay):
    thread_code = load
    problem_text = text
    relay(REST)
func new_thread(what = nil):
    if type(what) == "function":
        return Thread(what)
    let name = nil
    let b = nil
    if type(what) == "string":
        if len(what) >= 1024 or what.contains("\n"):
            b = what
            name = "string"
        else:
            if not files.has(what):
                fail("Could not open file " .. what .. ". Does not exist.")
            b = files.bytes(what)
            name = what
    elif is_instance(what, File):
        b = files.bytes(what.name)
        name = what.name
    elif is_instance(what, Data):
        b = what.bytes_()
        name = what.name if is_instance(what, FileData) else "Thread code"
    else:
        fail(f"bad argument #1 to 'newThread' (Data expected, got {got(what)})")
    if thread_code == nil:
        fail("love.thread.newThread takes a function here; code in text is for Lua games")
    let t = Thread(nil)
    t.code = Loader(b if type(b) == "string" else _ldata.text(b), name)
    return t
func get_channel(name = nil):
    name = need_name(name, 1, "getChannel")
    named[name] ??= Channel()
    return named[name]
export const thread = {newThread: new_thread, newChannel: () => Channel(), getChannel: get_channel}
