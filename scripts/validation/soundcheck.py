"""Round-trip the synthesis through the target AAC codec before committing 900 frames."""
import json
from pathlib import Path
import tempfile
from verify import Report, run, sound


with tempfile.TemporaryDirectory() as scratch:
    path = Path(scratch)
    audio = path / 'mix.m4a'
    report = Report(Path('preview'))
    run('ffmpeg','-nostdin','-v','error','-i','mix.wav','-c:a','aac','-b:a','256k',audio)
    run('ffmpeg','-nostdin','-v','error','-i',audio,'-f','f32le',path / 'audio.raw')
    sound(path, report)
    packets = json.loads(run('ffprobe','-v','error','-show_entries','frame=pts,pkt_size',
                             '-of','json',audio))['frames']
    bitrate = sum(int(p['pkt_size']) for p in packets if 0 <= p['pts'] < 25*48000)*8/25000
    report.lines.append(f'Active AAC rate: {bitrate:.2f} kb/s')
    report.check(abs(bitrate-256)<25.6, 'AAC bitrate outside tolerance')
    text = '\n'.join(report.lines + report.errors)
    print(text)
    Path('preview/audio.txt').write_text(text+'\n', encoding='utf-8')
    if report.errors:
        raise SystemExit(1)
