"""Prints the correctly rounded cos and sin of d x 11.25 deg as the C table in
tests/unit/test_tracer_camera.c. Python floats round like C doubles without fused multiply-add,
so replaying the camera.c formula here proves its bits."""

import math
from decimal import Decimal, localcontext
from enum import Enum

PRECISION_DIGITS = 80
AGREEMENT_DIGITS = 70
SERIES_CUTOFF_DIGITS = 90
DECIMAL_BASE = 10
AGREEMENT = Decimal(DECIMAL_BASE) ** -AGREEMENT_DIGITS
SERIES_CUTOFF = Decimal(DECIMAL_BASE) ** -SERIES_CUTOFF_DIGITS

MACHIN_NEAR = 5
MACHIN_FAR = 239
MACHIN_NEAR_WEIGHT = 16
MACHIN_FAR_WEIGHT = 4

DIRECTIONS = 32
HALF_TURN = DIRECTIONS // 2
QUARTER_TURN = DIRECTIONS // 4
THREE_QUARTER_TURN = 3 * QUARTER_TURN

STEP_0 = 0
STEP_11_25 = 1
STEP_22_5 = 2
STEP_33_75 = 3
STEP_45 = 4
STEP_67_5 = 6
STEP_90 = QUARTER_TURN

HALF = 0.5


class Check(Enum):
    RADICALS = "the series and the nested radicals disagree"
    MIDPOINT = "lies too close to the midpoint between two doubles"
    FORMULA = "the camera.c formula gives other bits"


class TurnError(ArithmeticError):
    def __init__(self, check: Check, direction: int) -> None:
        super().__init__(f"direction {direction}: {check.value}")
        self.check = check
        self.direction = direction


def arctan_inverse(n: int) -> Decimal:
    term = Decimal(1) / n
    total = term
    odd = 1
    while abs(term) >= SERIES_CUTOFF:
        term = -term / (n * n)
        odd += 2
        total += term / odd
    return total


def alternating_series(x: Decimal, first_term: Decimal, first_power: int) -> Decimal:
    term = first_term
    total = Decimal(0)
    power = first_power
    while abs(term) >= SERIES_CUTOFF:
        total += term
        term = -term * x * x / ((power + 1) * (power + 2))
        power += 2
    return total


def radical_cosine(steps: int) -> Decimal:
    folded = steps % DIRECTIONS
    if folded > HALF_TURN:
        folded = DIRECTIONS - folded
    if folded > QUARTER_TURN:
        return -radical_cosine(HALF_TURN - folded)
    if folded == STEP_0:
        return Decimal(1)
    return ((1 + radical_cosine(2 * folded)) / 2).sqrt()


def agree(a: Decimal, b: Decimal) -> bool:
    return abs(a - b) < AGREEMENT


def nearest_double(value: Decimal, direction: int) -> float:
    if abs(value) < AGREEMENT:
        return 0.0
    rounded = float(value)
    half_ulp = Decimal(math.ulp(rounded)) / 2
    if half_ulp - abs(Decimal(rounded) - value) <= AGREEMENT:
        raise TurnError(Check.MIDPOINT, direction)
    return rounded


def reference_turns() -> list[tuple[float, float]]:
    turns = []
    with localcontext(prec=PRECISION_DIGITS):
        pi = MACHIN_NEAR_WEIGHT * arctan_inverse(MACHIN_NEAR) - MACHIN_FAR_WEIGHT * arctan_inverse(
            MACHIN_FAR
        )
        for d in range(DIRECTIONS):
            angle = pi * d / HALF_TURN
            cosine = alternating_series(angle, Decimal(1), 0)
            sine = alternating_series(angle, angle, 1)
            radical_sine = radical_cosine(d + THREE_QUARTER_TURN)
            if not (agree(cosine, radical_cosine(d)) and agree(sine, radical_sine)):
                raise TurnError(Check.RADICALS, d)
            turns.append((nearest_double(cosine, d), nearest_double(sine, d)))
    return turns


def half_angle_cosine(whole_cosine: float) -> float:
    return math.sqrt((1.0 + whole_cosine) * HALF)


def camera_c_turns() -> list[tuple[float, float]]:
    cosines = [0.0] * (STEP_90 + 1)
    cosines[STEP_0] = 1.0
    cosines[STEP_90] = 0.0

    def halve(whole: int, half: int) -> None:
        cosines[half] = half_angle_cosine(cosines[whole])
        cosines[STEP_90 - half] = HALF * cosines[STEP_90 - whole] / cosines[half]

    cosines[STEP_45] = half_angle_cosine(cosines[STEP_90])
    halve(STEP_45, STEP_22_5)
    halve(STEP_22_5, STEP_11_25)
    halve(STEP_67_5, STEP_33_75)

    def direction_cosine(direction: int) -> float:
        from_north = direction if direction <= HALF_TURN else DIRECTIONS - direction
        if from_north <= STEP_90:
            return cosines[from_north]
        return -cosines[HALF_TURN - from_north]

    return [
        (direction_cosine(d), direction_cosine((d + THREE_QUARTER_TURN) % DIRECTIONS))
        for d in range(DIRECTIONS)
    ]


def c_hex(x: float) -> str:
    mantissa, exponent = x.hex().split("p")
    return f"{mantissa.rstrip('0').rstrip('.')}p{exponent}"


def table_lines() -> list[str]:
    reference = reference_turns()
    for d, (want, got) in enumerate(zip(reference, camera_c_turns(), strict=True)):
        if [x.hex() for x in want] != [x.hex() for x in got]:
            raise TurnError(Check.FORMULA, d)
    return [f"\t{{ {c_hex(cosine)}, {c_hex(sine)} }}," for cosine, sine in reference]


def main() -> None:
    print("\n".join(table_lines()))


if __name__ == "__main__":
    main()
