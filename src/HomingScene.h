extern void detect_homing_info();
extern void set_axis_homed(int axis);

// True once a homing cycle has finished (Homing -> Idle) since FluidNC last
// started. False at pendant startup, and set back to false when FluidNC's
// start-up banner arrives or it reports alarm 14 (Unhomed). While false, the
// Homing scene's green button reads "Home Table" instead of "Home".
extern bool table_homed;
