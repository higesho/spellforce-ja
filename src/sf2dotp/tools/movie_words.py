# 英語音声（Bink の 1 本目の音声）を単語ごとの時刻つきで書き起こす: work/movie_words.json {addon3/名前: [[開始秒, 終了秒, 語], ...]}
#   python -X utf8 tools/movie_words.py
# 2 本目の音声はドイツ語。_01 付きのファイルは同じ音声なので書き起こさない。
import os, json, subprocess, tempfile
from faster_whisper import WhisperModel
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
GAME = os.path.join(ROOT, '..')
OUT = os.path.join(ROOT, 'work', 'movie_words.json')
NAMES = ['intro', 'middle_1', 'outro'] + ['tutorial/tutorial_%d' % i for i in range(1, 7)]
PROMPT = 'Zazhut, Ereon, Zarach, Craig Unshalak, Shaikan, Nameless, Shapers, Silver Weaver, Westgard, Eo, Hokan Ashir, Malanga Green, Sorayan.'


def main():
    res = {}
    m = WhisperModel('large-v3', device='cuda', compute_type='float16', local_files_only=True)
    for n in NAMES:
        f = os.path.join(GAME, 'addon3', 'video', n.replace('/', os.sep) + '.bik')
        wav = os.path.join(tempfile.gettempdir(), 'sf2asr.wav')
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', f, '-map', '0:1', '-ac', '1', '-ar', '16000', wav], check=True)
        segs, info = m.transcribe(wav, language='en', vad_filter=True, beam_size=5, word_timestamps=True,
                                  condition_on_previous_text=False, initial_prompt=PROMPT)
        ws = []
        for s in segs:
            for w in s.words: ws.append([round(w.start, 2), round(w.end, 2), w.word])
        res['addon3/' + n.split('/')[-1]] = ws
        print(n, len(ws), flush=True)
    json.dump(res, open(OUT, 'w', encoding='utf-8'), ensure_ascii=False)


if __name__ == '__main__':
    main()
