# word-level ASR of the Bink movies: work/movie/words.json {name: [[start, end, word], ...]}
#   python -X utf8 tools/movie_words.py [name...]
import os, sys, json, glob, subprocess, tempfile
from faster_whisper import WhisperModel
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
VID = os.path.join(ROOT, '..', 'videos')
OUT = os.path.join(ROOT, 'work', 'movie', 'words.json')


def main():
    fs = sorted(glob.glob(os.path.join(VID, '*.bik')))
    if len(sys.argv) > 1:
        fs = [f for f in fs if os.path.splitext(os.path.basename(f))[0].lower() in sys.argv[1:]]
    res = json.load(open(OUT, encoding='utf-8')) if os.path.exists(OUT) else {}
    m = WhisperModel('large-v3', device='cuda', compute_type='float16', local_files_only=True)
    for f in fs:
        name = os.path.splitext(os.path.basename(f))[0].lower()
        wav = os.path.join(tempfile.gettempdir(), 'sfasr.wav')
        r = subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', f, '-vn', '-ac', '1', '-ar', '16000', wav])
        if r.returncode:
            print(name, 'no audio', flush=True); continue
        segs, _ = m.transcribe(wav, language='en', vad_filter=True, beam_size=5,
                               condition_on_previous_text=False, word_timestamps=True)
        res[name] = [[round(w.start, 2), round(w.end, 2), w.word] for s in segs for w in s.words]
        print(name, len(res[name]), flush=True)
        json.dump(res, open(OUT, 'w', encoding='utf-8'), ensure_ascii=False)


if __name__ == '__main__':
    main()
