# DotP ムービーの声を書き起こす: work/movie_asr.json {addon3/名前#音声番号: [[開始秒, 終了秒, 英語], ...]}
#   python -X utf8 tools/movie_asr.py
# Bink に音声が 2 本ある（intro など）ので、本ごとに書き起こして比べる
import os, json, glob, subprocess, tempfile
from faster_whisper import WhisperModel
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
GAME = os.path.join(ROOT, '..')
OUT = os.path.join(ROOT, 'work', 'movie_asr.json')


def audio_streams(f):
    r = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'a', '-show_entries', 'stream=index', '-of', 'csv=p=0', f],
                       capture_output=True, text=True)
    return [int(x) for x in r.stdout.split()]


def main():
    files = sorted(glob.glob(os.path.join(GAME, 'addon3', 'video', '*.bik')) + glob.glob(os.path.join(GAME, 'addon3', 'video', 'tutorial', '*.bik')))
    res = json.load(open(OUT, encoding='utf-8')) if os.path.exists(OUT) else {}
    m = WhisperModel('large-v3', device='cuda', compute_type='float16', local_files_only=True)
    for f in files:
        for st in audio_streams(f):
            name = 'addon3/%s#%d' % (os.path.splitext(os.path.basename(f))[0], st)
            if name in res: continue
            wav = os.path.join(tempfile.gettempdir(), 'sf2asr.wav')
            r = subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', f, '-map', '0:%d' % st, '-ac', '1', '-ar', '16000', wav])
            if r.returncode:
                print(name, 'no audio', flush=True)
                continue
            segs, info = m.transcribe(wav, language='en', vad_filter=True, beam_size=5, condition_on_previous_text=False)
            res[name] = [[round(s.start, 2), round(s.end, 2), s.text.strip()] for s in segs]
            print(name, len(res[name]), round(info.duration, 1), flush=True)
            json.dump(res, open(OUT, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)


if __name__ == '__main__':
    main()
