"""Reviewed dynamic UI formats and remaining display enum groups.

Checks exact native evidence per product. UI samples are retained for testing
the real runtime template matcher, rather than counting printf source keys.
"""
from audit_ui_coverage import ROOT, OUT, PRODUCTS, analysis, dictionaries, read, write
from formal_dictionary import save_dictionary, load_dictionary

FORMATS = {
    '2FA Code on "%s"': ('"%s" 上的双重验证代码', '2FA Code on "Authenticator"', '"Authenticator" 上的双重验证代码'),
    '"%s" node missing $(variation) variable in filename / directory':
        ('"%s" 节点的文件名或目录中缺少 $(variation) 变量', '"Export" node missing $(variation) variable in filename / directory', '"Export" 节点的文件名或目录中缺少 $(variation) 变量'),
}
ENUMS = {
    'BinarizeAlpha': 'Alpha 二值化',
    'ReverseBinarizeAlpha': '反向 Alpha 二值化',
    'ColorKey': '色键',
    'Little_Endian': '小端序',
    'Big_Endian': '大端序',
    'Iterate_on_all_mips': '在所有 Mip 层级上迭代',
    'Iterate_per_mip': '逐 Mip 层级迭代',
    'Iterate_mip_times': '按 Mip 层级次数迭代',
    'Velocity_Staggered': '交错网格速度',
    'Velocity_Centered': '单元中心速度',
    'Num_Vertices': '顶点数',
    'Num_Triangles': '三角形数',
}


def main():
    summaries = {}
    for product in PRODUCTS:
        native = {x['text'] for x in read(analysis(product) / 'odin-strings.json')}
        document = load_dictionary(product)
        before = dictionaries(product)
        translations, templates, samples, evidence = {}, {}, [], []
        for source, (target, sample, expected) in FORMATS.items():
            if source not in native:
                continue
            if source not in document.get('templates', {}) and source not in before:
                templates[source] = target
                samples.append({'source': source, 'target': target, 'sample': sample, 'expected': expected})
        if '%d Frame%s total' in native:
            for source in ('%d Frame total', '%d Frames total'):
                if source not in document.get('templates', {}) and source not in before:
                    templates[source] = '共 %d 帧'
                    samples.append({'source': source, 'target': '共 %d 帧', 'sample': source.replace('%d','24'), 'expected':'共 24 帧'})
        for raw, target in ENUMS.items():
            if raw not in native:
                continue
            for source in {raw.replace('_', ' '), ' '.join(x[:1].upper()+x[1:] for x in raw.split('_'))}:
                if source not in before:
                    translations[source] = target
                    evidence.append({'source':source,'native':raw,'translation':target})
        save_dictionary(ROOT / product / 'source/dictionaries/dictionary_zh.json',
                        {'translations': translations, 'templates': templates})
        after = dictionaries(product)
        assert all(after[k] == v for k,v in before.items())
        summaries[product] = {'before':len(before),'added':len(translations),'after':len(after),
                              'templates_added':len(templates),'evidence':evidence,'test_samples':samples}
        print(product, len(translations), 'exact labels;', len(templates), 'dynamic formats;', len(after), 'total exact')
    write(OUT / 'dynamic-completion-summary.json', summaries)


if __name__ == '__main__':
    main()
