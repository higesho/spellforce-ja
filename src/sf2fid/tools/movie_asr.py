# DLC ムービーの声を書き起こす: work/movie_asr.json {dlc/名前: [[開始秒, 終了秒, 英語], ...]}
#   python -X utf8 tools/movie_asr.py
import os, json, glob, subprocess, tempfile
from faster_whisper import WhisperModel
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
GAME = os.path.join(ROOT, '..')
OUT = os.path.join(ROOT, 'work', 'movie_asr.json')


def main():
    files = sorted(glob.glob(os.path.join(GAME, 'dlc', 'Video', '*.bik')))
    res = {}
    m = WhisperModel('large-v3', device='cuda', compute_type='float16', local_files_only=True)
    for f in files:
        name = 'dlc/' + os.path.splitext(os.path.basename(f))[0]
        wav = os.path.join(tempfile.gettempdir(), 'sf2asr.wav')
        r = subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', f, '-vn', '-ac', '1', '-ar', '16000', wav])
        if r.returncode:
            print(name, 'no audio', flush=True)
            continue
        segs, info = m.transcribe(wav, language='en', vad_filter=True, beam_size=5, condition_on_previous_text=False)
        res[name] = [[round(s.start, 2), round(s.end, 2), s.text.strip()] for s in segs]
        print(name, len(res[name]), round(info.duration, 1), flush=True)
        json.dump(res, open(OUT, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)


if __name__ == '__main__':
    main()
