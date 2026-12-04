(function () {
    const BSP = 127
    const COLS = 40
    const ROWS = 24
    const CWPX = 5  // canvas pixels per ch width
    const CHPX = 10 // canvas pixels per ch height
    // canvas is thus w=200 h=240
    const SCROLLSZ = (COLS+1)*(ROWS-1)
    const EMPTY_ROW = ' '.repeat(COLS) + '\n'
    const EMPTY_SCREEN = (() => {
        return EMPTY_ROW.repeat(ROWS)
    })();

    const utfDec = new TextDecoder()
    const utfEnc = new TextEncoder()
    const $el = (id) => document.getElementById(id)

    let wasm = null
    let screen_text = null
    let screen_pixels = null
    let vm_input = null  //  entire input to send to wasm in iobuff sized chunks
    let editor = null
    let wasm_mem_snapshot = null
    let row = 0, col = 0

    addEventListener("DOMContentLoaded", (_) => {
        editor = $el("editor")
        kbd_input = $el("kbd-input")
        const screen_node = $el("screen")
        screen_text = screen_node.firstChild
        fetch("dev.sf").then(async (res) => {
            editor.textContent = await res.text()
        })
        $el("run").onclick = rerun_code
        $el("reset").onclick = reset_vm

        const screen_canvas = $el("pxscreen")
        screen_canvas.width = COLS * CWPX
        screen_canvas.height = ROWS * CHPX
        screen_pixels = screen_canvas.getContext('2d')

        const stl = getComputedStyle(screen_node)
        const W = screen_node.clientWidth - parseFloat(stl.paddingLeft) - parseFloat(stl.paddingRight)
        const H = screen_node.clientHeight - parseFloat(stl.paddingTop) - parseFloat(stl.paddingBottom)
        const CW = W / COLS
        const CH = H / ROWS

        clear_screen()

        // keyboard input
        kbd_input.addEventListener("input", (e) => {
            let val = null
            if (e.inputType == "deleteContentBackward") {
                val = BSP
            }
            else if (e.inputType == "insertText") {
                val = e.data.charCodeAt(0);
            }
            console.log("key",val)
            wasm.saladcore_event((val<<8)|1)
        })
        // touch input
        kbd_input.addEventListener("click", (e) => {
            const y = (e.offsetY - CH/2) / H
            const x = (e.offsetX - CW/2) / W
            if (x>0 && x<1 && y>0 && y<1) {
                const cx = Math.floor(x * COLS)
                const cy = Math.floor(y * ROWS)
                console.log("tap",cx,cy)
                wasm.saladcore_event(((cy&0xff)<<16)|((cx&0xff)<<8)|2)
            }
        })
    });

    function get_theme_fg_color_u32() {
        const styles = getComputedStyle(document.documentElement);
        const color = styles.getPropertyValue('--text-color').trim() || '#000000FF'
        const rgba = parseInt(color.slice(1), 16) >>> 0
        return ((rgba & 0xff) << 24) | (rgba >> 8)
    }

    function clear_row_pixels(x,y,w) {
        screen_pixels.clearRect(x*CWPX, y*CHPX, w*CWPX, CHPX);
    }

    function vm_array(addr, len) {
        return new Uint8Array(wasm.memory.buffer, Number(addr), len)
    }

    function row_repl(msg) {
        if (row >= ROWS) return ""
        const dsti = (COLS+1)*row+col
        const left = COLS - col
        const len = Math.min(left, msg.length)
        clear_row_pixels(col, row, len)
        screen_text.replaceData(dsti, len, msg.slice(0, len))
        col += len
        return msg.slice(len)
    }

    function screen_scroll() {
        screen_text.replaceData(0, SCROLLSZ, screen_text.data.slice(COLS+1, SCROLLSZ))
        screen_text.replaceData(SCROLLSZ, COLS+1, EMPTY_ROW)
    }

    function screen_nl() {
        if (row == ROWS-1) screen_scroll();
        row = Math.min(row+1, ROWS-1);
    }

    function screen_put(msg) {
        while (col + msg.length >= COLS) {
            msg = row_repl(msg)
            col = 0; screen_nl()
        }
        msg = row_repl(msg)
        col += msg.length
    }

    const CURSOR_POS_RE = /\[(?<row>\d+)?(?:;(?<col>\d+))?[Hf]/;
    const SIXEL_ATTR_RE = /Pq"\d+;\d+;(\d+);(\d+)/;

    function clear_screen() {
        screen_text.data = EMPTY_SCREEN
        screen_pixels.clearRect(0, 0, COLS * CWPX, ROWS * CHPX)
        row = col = 0
    }

    function parse_sixels(sixels, w, h) {
        console.log({ w, h });
        const img_data = screen_pixels.createImageData(w, h);
        const u32_array = new Uint32Array(img_data.data.buffer);
        const fg = get_theme_fg_color_u32()
        u32_array.fill(0);
        parseMonochromeSixel(sixels, w, h, u32_array, fg)
        screen_pixels.putImageData(img_data, col*CWPX, row*CHPX);
    }

    function handle_esc_sequence(arr) {
        if (arr[0] != 27) return false
        const seq = utfDec.decode(arr.slice(1,32)) // max to match from
        let m;
        if (seq == "[2J") clear_screen()
        else if((m = seq.match(CURSOR_POS_RE))) {
            row = Number(m.groups.row || 0);
            col = Number(m.groups.col || 0);
        } else if(seq.startsWith('Pq"1;1;')) {
            const sixel_attr = seq.match(SIXEL_ATTR_RE);
            const w = Number(sixel_attr[1]);
            const h = Number(sixel_attr[2]);
            parse_sixels(arr.slice(1+sixel_attr[0].length), w, h)
        }
        return true
    }

    function js_io_write(addr, len) {
        if (!len) return
        const arr = vm_array(addr, len)
        //console.log(arr)
        if (handle_esc_sequence(arr)) return
        let msgs = utfDec.decode(arr).split(/(\n)/)
        for (let msg of msgs) {
            if (msg == '\n') {
                col = 0; screen_nl();
            } else {
                screen_put(msg)
            }
        }
    }

    function js_io_read(addr, len) {
        if (!vm_input) return 0;
        const read_sz = Math.min(len, vm_input.length)
        const dst = vm_array(addr, len)
        dst.set(vm_input.slice(0, read_sz))
        vm_input = vm_input.slice(read_sz)
        return read_sz
    }

    function js_on_error(code) {
        throw new Error(code)
    }

    function set_vm_input(str) {
        vm_input = utfEnc.encode(str + "\n")
    }

    function rerun_code() {
        clear_screen()
        set_vm_input(editor.value)
        wasm.saladcore_js_exec()
        kbd_input.scrollIntoView({block: "start"})
        kbd_input.focus()
    }

    function reset_vm() {
        clear_screen()
        const currentMemory = new Uint8Array(wasm.memory.buffer);
        currentMemory.set(wasm_mem_snapshot);
        wasm.saladcore_js_init()
    }

    function js_io_trace(addr, len) {
        const msg = utfDec.decode(vm_array(addr, len))
        console.log(msg)
    }

    (async () => {
        const wasm_imports={js_io_write, js_io_read, js_on_error, js_io_trace}
        // init wasm module
        const { instance } = await WebAssembly.instantiateStreaming(
            fetch("salad.wasm"), {env:wasm_imports}
        );
        wasm = instance.exports
        wasm_mem_snapshot = new Uint8Array(wasm.memory.buffer.slice(0));
        wasm.saladcore_js_init()
    })()

    function parseMonochromeSixel(data, width, height, bitmap, fg) {
        let x = 0;
        let y = 0; // Tracks the top Y-coordinate of the current 6-pixel-high band
        let i = 0;
        const len = data.length;
        const dollar = 36
        const minus = 45
        const exclam = 33
        const esc = 27

        // Helper to read multi-digit integers (for repeat counts and raster attributes)
        const readInt = () => {
            let res = 0;
            while (i < len && data[i] >= 48 && data[i] <= 57) {
                res = res*10 + (data[i++]-48);
            }
            return res
        };

        while (i < len) {
            const code = data[i];
            if (code === dollar) {
                // Graphics Carriage Return: move X back to 0 on the same 6-pixel band
                x = 0;
                i++;
            } else if (code === minus) {
                // Graphics New Line: move X to 0 and advance Y down by 6 pixels
                x = 0;
                y += 6;
                i++;
            } else if (code === exclam) {
                // Repeat Introducer: !<count><sixel_char>
                i++;
                const count = readInt() || 1;
                if (i < len) {
                    const sixelCode = data[i++];
                    if (sixelCode >= 63 && sixelCode <= 126) {
                    drawSixelColumn(sixelCode - 63, count);
                    }
                }
            } else if (code >= 63 && code <= 126) {
                // Standard Sixel Data Character ('?' = 63 to '~' = 126)
                drawSixelColumn(code - 63, 1);
                i++;
            } else if (code === esc) {
                return // sixel end is esc\
            } else {
                // Ignore whitespace, newlines, or unknown control characters
                i++;
            }
        }

        function drawSixelColumn(bits, repeat) {
            // Only process if at least one of the 6 vertical bits is set
            if (bits > 0) {
                for (let bit = 0; bit < 6; bit++) {
                    if ((bits & (1 << bit)) !== 0) {
                        const py = y + bit;
                        if (py >= height || (x+repeat-1) >= width) continue
                        for (let r = 0; r < repeat; r++) {
                            bitmap[py * width + x + r] = fg
                        }
                    }
                }
            }
            x += repeat;
        }

        return bitmap;
    }

})()