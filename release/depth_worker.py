"""usage: depth_worker.py VIDEO OUTDIR SMOOTH(0..0.95) MODE(depth) [KIND(video|still|sequence)]
Writes depth and normal for each frame, overwriting in place."""
import os, re, sys, time, traceback
import cv2
import numpy as np
import onnxruntime as ort

src, out, smooth, mode = sys.argv[1], sys.argv[2], float(sys.argv[3]), sys.argv[4]
kind = sys.argv[5] if len(sys.argv) > 5 else "video"

def status(done, total, state):
    try:
        with open(os.path.join(out, "progress.txt"), "w") as f:
            f.write(f"{done} {total} {state}")
    except OSError:
        pass  # panel may be reading; next update wins

def check_cancel(i, n):
    if os.path.exists(os.path.join(out, "cancel")):
        status(i, n, "cancelled"); sys.exit(0)

done_file = os.path.join(out, "smoothing.txt")

def save(name, img):  # written aside then swapped, so a frame is never half written
    path = os.path.join(out, name)
    cv2.imencode(".png", img)[1].tofile(path + ".tmp")
    for _ in range(20):
        try:
            return os.replace(path + ".tmp", path)
        except PermissionError:  # After Effects may be reading the old frame
            time.sleep(0.25)
    os.replace(path + ".tmp", path)

def normal_map(d, strength=0.25):
    d = cv2.GaussianBlur(d, (0, 0), 1)
    k = strength * d.shape[1] / 32  # Scharr weights sum to 32
    gx = cv2.Scharr(d, cv2.CV_32F, 1, 0) * k
    gy = cv2.Scharr(d, cv2.CV_32F, 0, 1) * k
    v = np.dstack((-gx, gy, np.ones_like(d)))
    v /= np.linalg.norm(v, axis=2, keepdims=True)
    return ((v[..., ::-1]*0.5 + 0.5)*65535).astype(np.uint16)

gpu = int(sys.argv[6]) if len(sys.argv) > 6 else 3  # 1 off, 2 on, 3 on if supported

def fell_back(reason):  # the panel shows this while the job carries on
    with open(os.path.join(out, "gpu_fallback.txt"), "w") as f: f.write(str(reason))

def session(mode):
    model = os.path.join(os.path.dirname(sys.executable if getattr(sys, "frozen", False) else os.path.abspath(__file__)), "model.onnx")
    cpu = ["CPUExecutionProvider"]
    have = ort.get_available_providers()
    use = [p for p in ("CUDAExecutionProvider", "DmlExecutionProvider", "CoreMLExecutionProvider") if p in have]
    if mode != 1 and use:
        opts = ort.SessionOptions(); opts.enable_mem_pattern = False  # required by DirectML
        try:
            s = ort.InferenceSession(model, opts, providers=use + cpu)
            if s.get_providers()[0] in use: return s
            fell_back("the GPU provider did not start")
        except Exception as e:
            fell_back(e)
    elif mode == 2:
        fell_back("no supported GPU was found")
    return ort.InferenceSession(model, providers=cpu)

def box(a, r):
    return cv2.boxFilter(a, -1, (2*r+1, 2*r+1))

def refine(d, g, eps=1e-3):
    """Guided filter: snaps soft depth edges to the edges in the footage."""
    r = max(2, g.shape[1] // 200)
    mg, md = box(g, r), box(d, r)
    a = (box(g*d, r) - mg*md) / (box(g*g, r) - mg*mg + eps)
    b = md - a*mg
    return np.clip(box(a, r)*g + box(b, r), 0, 1)

def follow_motion(dis, prev_d, prev_g, g):
    """Warps the previous frame's depth and picture onto the current frame."""
    h, w = g.shape
    s = min(1.0, 640 / w)
    cur8, old8 = [cv2.resize((a*255).astype(np.uint8), None, fx=s, fy=s) for a in (g, prev_g)]
    flow = cv2.resize(dis.calc(cur8, old8, None), (w, h)) / s
    gx, gy = np.meshgrid(np.arange(w, dtype=np.float32), np.arange(h, dtype=np.float32))
    mx, my = gx + flow[..., 0], gy + flow[..., 1]
    return [cv2.remap(a, mx, my, cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE) for a in (prev_d, prev_g)]

def read_image(path):  # handles non-ASCII Windows paths
    img = cv2.imdecode(np.fromfile(path, np.uint8), cv2.IMREAD_COLOR)
    if img is None: raise RuntimeError("Cannot read " + path)
    return img

def read_video(cap):
    while True:
        ok, bgr = cap.read()
        if not ok: return
        yield bgr

def open_source():
    """Returns (frame count, frames)."""
    if kind == "video":
        cap = cv2.VideoCapture(src)
        if not cap.isOpened(): raise RuntimeError("Cannot open " + src)
        return int(cap.get(cv2.CAP_PROP_FRAME_COUNT)), read_video(cap)
    files = [src]
    folder, name = os.path.split(src)
    m = re.match(r"(.*?)(\d+)(\.[^.]+)$", name)
    if kind == "sequence" and m:
        pattern = re.compile(re.escape(m[1]) + r"(\d+)" + re.escape(m[3]) + "$", re.I)
        found = [(int(x[1]), f) for f in os.listdir(folder) if (x := pattern.match(f))]
        files = [os.path.join(folder, f) for num, f in sorted(found) if num >= int(m[2])]
    return len(files), (read_image(f) for f in files)

def depth():
    sess = session(gpu)
    n, frames = open_source()
    mean = np.array([0.485, 0.456, 0.406], np.float32)
    std = np.array([0.229, 0.224, 0.225], np.float32)
    prev = prev_g = rng = None
    dis = cv2.DISOpticalFlow_create(cv2.DISOPTICAL_FLOW_PRESET_MEDIUM)
    i = 0
    changed = 0.0  # how much smoothing altered the maps
    for bgr in frames:
        check_cancel(i, n)
        h, w = bgr.shape[:2]
        s = 518 / min(h, w)
        size = (round(w*s/14)*14, round(h*s/14)*14)
        x = cv2.cvtColor(cv2.resize(bgr, size), cv2.COLOR_BGR2RGB).astype(np.float32) / 255
        x = ((x - mean) / std).transpose(2, 0, 1)[None]
        try:
            d = sess.run(None, {sess.get_inputs()[0].name: x})[0].squeeze()
        except Exception:
            if sess.get_providers()[0] == "CPUExecutionProvider": raise
            fell_back("the GPU stopped while running")
            sess = session(1)  # the GPU failed while running (often out of memory)
            d = sess.run(None, {sess.get_inputs()[0].name: x})[0].squeeze()
        cur = np.percentile(d, [1, 99])
        rng = cur if rng is None else smooth*rng + (1-smooth)*cur
        d = np.clip((d - rng[0]) / max(rng[1] - rng[0], 1e-6), 0, 1)
        d = cv2.resize(d.astype(np.float32), (w, h))
        g = cv2.cvtColor(bgr, cv2.COLOR_BGR2GRAY).astype(np.float32) / 255
        d = refine(d, g)
        if prev is not None and smooth > 0:  # motion-compensated; backs off where matching fails
            old_d, old_g = follow_motion(dis, prev, prev_g, g)
            a = smooth * np.exp(-12 * cv2.GaussianBlur(np.abs(g - old_g), (0, 0), 3))
            changed += float(np.mean(a * np.abs(old_d - d)))
            d = a*old_d + (1-a)*d
        prev, prev_g = d, g
        if i == 0 and os.path.exists(done_file):
            os.remove(done_file)  # the set is mixed until this run completes
        save(f"depth_{i:05d}.png", (d*65535).astype(np.uint16))
        save(f"normal_{i:05d}.png", normal_map(d))
        i += 1
        status(i, max(n, i), "running")
    if i == 0: raise RuntimeError("No frames decoded")
    with open(os.path.join(out, "info.txt"), "w") as f:
        f.write(f"worker version 3\nsmoothing {smooth}\nframes {i}\n"
                f"average change from smoothing {100*changed/max(i-1, 1):.3f}% of depth range\n")
    with open(done_file, "w") as f: f.write(f"{smooth:.2f} {i}")
    with open(os.path.join(out, "device.txt"), "w") as f: f.write(sess.get_providers()[0])
    status(i, i, "done")

try:
    os.makedirs(out, exist_ok=True)
    depth()
except Exception:
    with open(os.path.join(out, "error.log"), "w") as f: f.write(traceback.format_exc())
    status(0, 1, "error")
