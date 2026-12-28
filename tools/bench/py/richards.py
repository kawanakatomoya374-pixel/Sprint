class Task:
    def __init__(self, id, prio):
        self.id = id
        self.prio = prio
        self.count = 0
        self.state = 0
    def run(self, n):
        return 0
class Idle(Task):
    def run(self, n):
        self.count += 1
        return (n * 3 + 1) % 1009
class Worker(Task):
    def run(self, n):
        self.count += 2
        return (n + self.prio) % 1013
class Handler(Task):
    def run(self, n):
        self.count += 3
        return (n * self.prio + 7) % 1019
class Device(Task):
    def run(self, n):
        self.count += 1
        return n ^ self.id
def main():
    tasks = []
    for i in range(40):
        k = i % 4
        if k == 0:
            tasks.append(Idle(i, i % 5))
        elif k == 1:
            tasks.append(Worker(i, i % 7))
        elif k == 2:
            tasks.append(Handler(i, i % 3 + 1))
        else:
            tasks.append(Device(i, i % 2))
    acc = 0
    n = 1
    for r in range(120000):
        for t in tasks:
            n = t.run(n)
            acc += n
    print(acc, tasks[0].count, tasks[5].count)
main()
