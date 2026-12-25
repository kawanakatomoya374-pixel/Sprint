# ---- graphics state ---------------------------------------------------------
let screen = nil                     # the frame shown in the window
let target = gfx.canvas(1, 1)        # what is drawn on: the screen or a Canvas
let canvas_of = nil                  # the active Canvas object, nil for the screen
let color = [1.0, 1.0, 1.0, 1.0]
let back = [0.0, 0.0, 0.0, 1.0]
let mat = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0]
let stack = []
let scissor = nil
let pen_font = nil
let line_width = 1.0
let line_style = "smooth"
let line_join = "miter"
let point_size = 1.0
let blend = ["alpha", "alphamultiply"]
let blend_name = "alpha"
let color_mask = [true, true, true, true]
let pending_shots = []
# what only the renderer of lib_gl.c can do; while any of it is in use, it draws instead of the canvas (`target`)
let shader = nil
let stencil_cmp = "always"
let stencil_ref = 0
let stencil_act = 0                  # > 0: inside love.graphics.stencil
let stencil_val = 0
let depth_cmp = "always"
let depth_write = false
let cull = "none"
let winding = "ccw"
let wire = false
let rend = nil                       # the renderer
let rich = false                     # is it what `target` is?
let plain_target = nil               # the canvas drawn on when nothing of the above is needed; nil: only the renderer can
let rts = []                         # the active canvases: [[Texture, layer, level], ...]; empty: the screen
let rts_ds = nil                     # [Texture, layer, level] of the depth/stencil canvas
let rts_flags = 0                    # setCanvas {depth = true (1), stencil = true (2)}
let depth_buffers = {}               # those made on demand, by size
let calls = {"drawcalls": 0, "canvasswitches": 0, "shaderswitches": 0, "images": 0, "canvases": 0, "fonts": 0, "texturememory": 0}
let default_mip = "linear"
let default_sharp = 0.0

# ---- the rest of the program's state: clock, input, window, events ----------
let clock = 0.0          # seconds since the start, as the frame loop sees it
let delta = 0.0
let fps = 0
let fps_from = 0.0
let fps_frames = 0
let real = false         # true: a real window; the clock is the computer's
let started = 0.0
let warnings_on = true
let win = nil
let keys = {}
let buttons = {}
let mouse_x = 0
let mouse_y = 0
let mouse_visible = true
let mouse_grabbed = false
let mouse_relative = false
let key_repeat = false
let text_input = true
let focused = true
let scans = {}           # scancodes held
let fingers = {}         # touches: id -> [x, y, pressure]
let hovered = true
let mouse_met = false
let seen = true
let icon = nil
let flags = {}
let caption = "Untitled"
let cursor = nil
let queue = []
let running = false
let exit_code = 0
let default_min = "linear"
let default_mag = "linear"
# love.thread
let threads = []               # those that run
let on_turn = nil              # the one whose code runs right now; nil: the program itself
let turn_from = 0.0
let named = {}                 # love.thread.getChannel
let thread_code = nil          # (code, name) -> a function: how code in text is loaded; set by the Lua side
let problem_text = (e) => e.message ?? to_string(e)
# love.joystick
let sticks = []               # those connected, in the order they came
let all_sticks = []
let mappings = {}             # GUID -> mapping string the program has set
let pads_seen = {}
