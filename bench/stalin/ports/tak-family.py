"""AI-authored ports of the public-domain Stalin tak.sc and cpstak.sc."""
import sys


def tak(x, y, z):
    if not y < x:
        return z
    return tak(tak(x - 1, y, z), tak(y - 1, z, x), tak(z - 1, x, y))


def cps_step(x, y, z, continuation):
    if not y < x:
        return lambda: continuation(z)

    def take_x():
        return cps_step(x - 1, y, z, after_x)

    def after_x(a):
        return cps_step(y - 1, z, x, lambda b: after_y(a, b))

    def after_y(a, b):
        return cps_step(z - 1, x, y, lambda c: cps_step(a, b, c, continuation))

    return take_x


def cpstak(x, y, z):
    step = cps_step(x, y, z, lambda value: value)
    while callable(step):
        step = step()
    return step


if __name__ == '__main__':
    work = {'tak': tak, 'cpstak': cpstak}[sys.argv[1]]
    for _ in range(1000):
        print(work(18, 12, 6))
