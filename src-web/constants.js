const baseUrl = import.meta.env?.BASE_URL ?? "/";

export const ROM_URL = `${baseUrl}roms/pocket-pogo-panic.gb`;
export const SAVE_KEY = "pocket-pogo-panic.sram.v1";

export const KEYBOARD_BINDINGS = {
  ArrowUp: "isPressingUp",
  ArrowDown: "isPressingDown",
  ArrowLeft: "isPressingLeft",
  ArrowRight: "isPressingRight",
  KeyZ: "isPressingB",
  z: "isPressingB",
  Z: "isPressingB",
  KeyX: "isPressingA",
  x: "isPressingA",
  X: "isPressingA",
  Space: "isPressingSelect",
  Enter: "isPressingStart",
  NumpadEnter: "isPressingStart"
};
