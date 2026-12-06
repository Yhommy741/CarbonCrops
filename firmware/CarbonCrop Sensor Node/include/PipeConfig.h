#pragma once
// =============================================================================
//  PipeConfig.h — installation of the AWD pipe the sensor looks down into
//
//          ┌──────────┐  <- sensor face
//          │  sensor  │
//          └────┬─────┘
//               │   ▲                 ▲
//               │   │ measured        │
//               │   │ distance        │ PIPE_SENSOR_TO_GROUND_CM
//         ~~~~~~│~~~▼~~~ water        │
//   ────────────┼─────────────────────▼──── ground (soil surface) = 0 cm
//               │  pipe (perforated below ground)
//               │
//
//   water level [cm] = PIPE_SENSOR_TO_GROUND_CM - measured distance
//
//   h = -(331.3 + 0.606 T) / 2 * t + Hs     (report)
//     h  water level from the soil surface [cm]
//     Hs sensor to soil surface [cm]         = PIPE_SENSOR_TO_GROUND_CM
//     t  echo time, there and back [us]      (Ultrasonic.cpp)
//     T  air temperature [°C]                = HCSR04_TEMPERATURE_C
//     (331.3 + 0.606 T) m/s = speed of sound; x 1e-4 converts m/s * us to cm
//     > 0  water above the ground (field flooded)
//     < 0  water below the ground, inside the pipe (e.g. -15 cm = "dry, irrigate")
//
//  Measure PIPE_SENSOR_TO_GROUND_CM with a ruler after installing the pipe:
//  from the sensor face straight down to the soil surface beside the pipe.
// =============================================================================

// Sensor face to the soil surface [cm] (Hs^ = 28.915 cm, measured, report)
#define PIPE_SENSOR_TO_GROUND_CM  28.915f

static_assert(PIPE_SENSOR_TO_GROUND_CM > 0.0f, "PIPE_SENSOR_TO_GROUND_CM must be > 0");
