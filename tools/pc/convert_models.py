#!/usr/bin/env python3
"""Converts the MediaPipe models in assets/models to ONNX for the Windows and
Linux game (assets-pc/models). Only the landmark models are needed: the PC
tracker finds people itself, so the person detector is not used.

    pip install tensorflow-cpu tf2onnx onnx onnxruntime
    python tools/pc/convert_models.py
"""
import os, subprocess, sys, tempfile, zipfile
import onnx
from onnx import utils

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(ROOT, 'assets', 'models')
DST = os.path.join(ROOT, 'assets-pc', 'models')

JOBS = [  # task file, model inside it, output, outputs to keep (landmarks, presence)
    ('pose_landmarker_lite.task', 'pose_landmarks_detector.tflite', 'pose_lite.onnx', ['Identity', 'Identity_1']),
    ('pose_landmarker_full.task', 'pose_landmarks_detector.tflite', 'pose_full.onnx', ['Identity', 'Identity_1']),
    ('face_landmarker.task', 'face_landmarks_detector.tflite', 'face_mesh.onnx', ['Identity', 'Identity_1']),
]


def main():
    os.makedirs(DST, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for task, inner, out, keep in JOBS:
            with zipfile.ZipFile(os.path.join(SRC, task)) as z:
                z.extract(inner, tmp)
            tfl = os.path.join(tmp, inner)
            full = os.path.join(tmp, out + '.full.onnx')
            subprocess.check_call([sys.executable, '-m', 'tf2onnx.convert', '--tflite', tfl, '--output', full, '--opset', '17'])
            m = onnx.load(full)
            utils.extract_model(full, os.path.join(DST, out), [i.name for i in m.graph.input], keep)
            print('wrote', out)


if __name__ == '__main__':
    main()
