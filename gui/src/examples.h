// The programs that New starts with, one for each language.
#pragma once

struct Example {
    const char* language;
    const char* source;
};

constexpr Example kExamples[] = {
    {"Ladder Diagram", R"(PROGRAM Main

VAR
    StartPB, StopPB, MotorRun, Motor : BOOL;
    StartDelay : TON;
END_VAR

LADDER MotorControl

    RUNG MotorSeal
        (StartPB | MotorRun) & !StopPB -> MotorRun;

    RUNG DelayedStart
        MotorRun & StartDelay:TON(PT := T#3s) -> Motor;

END_LADDER

END_PROGRAM
)"},
    {"Structured Text", R"(PROGRAM Main

VAR
    PumpRun, ResetPB, BatchDone : BOOL;
    FlowTotal, FlowRate, BatchTarget : REAL;
    RecipeNumber : INT;
    BatchTimer : TON;
END_VAR

ST BatchTotal

    IF ResetPB THEN
        FlowTotal := 0.0;
    ELSIF PumpRun THEN
        FlowTotal := FlowTotal + FlowRate;
    END_IF;

    CASE RecipeNumber OF
        1:    BatchTarget := 100.0;
        2..5: BatchTarget := 250.0;
    ELSE
        BatchTarget := 0.0;
    END_CASE;

    BatchTimer(IN := FlowTotal >= BatchTarget, PT := T#2s);
    BatchDone := BatchTimer.Q;

END_ST

END_PROGRAM
)"},
    {"Function Block Diagram", R"(PROGRAM Main

VAR
    TankTemp, SpeedSetpoint, SpeedTrim, MaxSpeed, SpeedOut : REAL;
    PumpRun, AlarmBypass, HighTempAlarm : BOOL;
    AlarmDelay : TON;
END_VAR

FBD TankControl

    NETWORK HighTemp
        WIRE TooHot := GT(TankTemp, 80.0);
        AlarmDelay:TON(IN := TooHot, PT := T#3s);
        AND(AlarmDelay.Q, !AlarmBypass) -> HighTempAlarm;

    NETWORK SpeedCommand
        WIRE Trimmed := ADD(SpeedSetpoint, SpeedTrim);
        WIRE Limited := LIMIT(0.0, Trimmed, MaxSpeed);
        SEL(PumpRun, 0.0, Limited) -> SpeedOut;

END_FBD

END_PROGRAM
)"},
    {"Sequential Function Chart", R"(PROGRAM Main

VAR
    StartPB, Fault, HighLevel, LowLevel : BOOL;
    EStopOK : BOOL := TRUE;    // FALSE when it is pressed or a wire is broken.
    ReadyLight, FillValve, Mixer, DrainValve : BOOL;
    BatchCount : INT;
END_VAR

SFC BatchSequence RESET WHEN !EStopOK

    STEP Idle INITIAL
        -> ReadyLight;
    END_STEP

    STEP Filling
        -> FillValve;
        DO CountBatch(ENTRY);
    END_STEP

    STEP Mixing
        -> Mixer;
    END_STEP

    STEP Draining
        -> DrainValve;
    END_STEP

    TRANSITION StartBatch  FROM Idle     TO Filling  WHEN StartPB & !Fault;
    TRANSITION Full        FROM Filling  TO Mixing   WHEN HighLevel;
    TRANSITION FillTooLong FROM Filling  TO Idle     WHEN GE(Filling.T, T#5m);
    TRANSITION Mixed       FROM Mixing   TO Draining WHEN GE(Mixing.T, T#30s);
    TRANSITION Empty       FROM Draining TO Idle     WHEN !LowLevel;

    ACTION CountBatch : ST
        BatchCount := BatchCount + 1;
    END_ACTION

END_SFC

END_PROGRAM
)"},
};
