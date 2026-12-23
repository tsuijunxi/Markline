# frozen_string_literal: true
# encoding: UTF-8
#
#  generate_render_corpus.rb
#  Markline
#
#  Created by tsuijunxi on 11/12/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

require 'digest'
require 'json'
require 'fileutils'

CASES = []

CASES << {
  id: '01-latin', title: 'The afternoon proof: a small-town printing journal',
  features: %w[latin accented-latin combining-marks paragraphs soft-breaks hard-breaks headings],
  layout: :prose,
  sections: [<<~'MD', <<~'MD'],
    # The afternoon proof

    The old print shop opens at twelve, after the market has quieted and before the school bell sends another wave of readers down the lane. Ada lays yesterday's proof beside a clean sheet. The two pages have identical words, yet one feels crowded and the other seems to breathe. This journal follows the work between those impressions: measuring a column, reading a sentence aloud, and finding the small decisions that make a long page hospitable.

    ## Paper before ink

    A page is a place with edges. The compositor reserves a generous lower margin because a thumb will eventually rest there. The first paragraph contains ordinary English, then café, naïve, façade, coöperate, São Tomé, and Ångström. A second spelling, café, ends with a combining accent rather than a precomposed letter. Both belong to the same sentence and both should remain readable when a narrow column moves a word to the next line.

    The proofreader says, *read the line for sense*, then says, **read it for shape**. These are different jobs. A correct sentence may still produce a distracting river of white space. A pleasing rectangle may hide a missing word. Neither the ruler nor the dictionary can complete the other's task.

    This source line ends softly,
    and this continuation belongs to the same paragraph. A deliberate pause follows here.  
    The next line begins after a hard break, while the paragraph still remembers its beginning.
  MD
    ## Closing the forme

    At dusk the shop prints a notice for the lending library. The notice has no grand claim: it names a room, a time, and the person holding the key. Ada keeps the rejected proof because it shows where the design changed. Tomorrow's apprentice will be able to compare the two without depending on a story told from memory.

    ### A final reading

    Read Zürich and Łódź beside ordinary station names; read résumé beside resume; read the small-cap instruction as ordinary text rather than a decorative demand. The last page should have the same quiet texture as the first. There is no bonus for squeezing one more line into the foot of the sheet when that line makes the reader lose their place.
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    Column measure | A narrow measure makes the long sentence turn more often, so the editor reads across several turns before judging the rhythm. She records where a clause ends, where the eye hesitates, and whether a new paragraph gives the reader a useful resting place. The margin is part of that decision, not leftover paper waiting to be filled.
    Letter spacing | The drawer contains a worn sample of every letter used on the notice. Ada compares a compact word with a widely spaced one, looking at the whole word rather than isolated shapes. A test with minimum and illumination exposes how repeated vertical strokes can make a line feel denser than its neighbors even at the same nominal size.
    Hyphen policy | The street name arrives as a long compound, and the compositor keeps its official spelling in the manuscript. The proof should show how the word behaves at the edge of a column without inventing a new address. An awkward turn is recorded as a layout observation; it is not quietly repaired by changing the source supplied by the librarian.
    Accent drawer | An apprentice sorts café, piñata, smörgåsbord, and jalapeño into the same tray as the unaccented examples. He checks each accent at the top of the line and each descender near the line below. The exercise asks whether the printed words remain complete, especially where a clipping boundary would be hard to notice on an otherwise ordinary paragraph.
    Reading distance | A proof inspected from a few inches away can reward details that disappear at normal reading distance. Ada stands back, holds the sheet at arm's length, and asks a colleague to read the notice without prompting. The colleague's pauses become annotations on a second sheet, preserving the difference between a typographic preference and a real interruption.
    Revision marks | A correction is useful only when the next worker can tell what changed. The ledger records the original phrase, the revised phrase, and the reason for the revision in separate sentences. The writer avoids explaining every tiny choice in the published notice; the production record carries that detail so the finished page can remain direct and calm.
    Damp afternoon | Rain changes the feel of the paper but not the wording approved at noon. The press operator checks a fresh impression against the dry proof under steady light, then waits before stacking the sheets. A small delay prevents a much larger reprint, and the journal describes the sequence plainly enough that tomorrow's shift can repeat it without guessing.
    Library delivery | The bundle goes to a room with a low window and an uneven table. The librarian reads the heading first, checks the date twice, and then follows the body paragraph to the final address. That practical route through the page matters more than the order in which the printer happened to set the type during the afternoon.
  ROWS
}

CASES << {
  id: '02-cjk', title: '运河沿岸的三种笔记',
  features: %w[cjk chinese japanese korean punctuation mixed-latin headings], layout: :headings,
  sections: [<<~'MD', <<~'MD'],
    # 运河沿岸的三种笔记

    清晨的调查从旧水闸开始。记录员没有急着写结论，而是把水位、岸线、台阶和居民经过的位置分别记在纸上。同一个地点可以有工程名称、地方俗称和地图索引，三者未必一致。本篇把这些名称放进连续长文，观察汉字、假名、谚文与 Latin 编号在窄行中的共同节奏。

    ## 第一册：岸边所见

    「川沿いの道は、朝と夕方で表情が変わる。」这句话来自交流记录，并不代替现场测量。另一位参与者写下“강가의 길은 천천히 읽는 지도입니다.”，随后用中文补充：先辨认路口，再判断方向。三种文字都保持原样，括号（附注）、书名号《水闸小记》、顿号、逗号和句号一起留在正文里。

    ### 第二册：名字的边界

    A-17号观察点位于石桥东侧，B-204号则在新修步道尽头。全角字符ＡＢＣ与半角 ABC 并列，数字２０２６和2026也并列。记录员不把所有字符强行统一，因为这些差异本身就是资料。段落遇到长地名时自然换行，下一段继续解释，既不靠空格撑开版面，也不把一句话切成很多独立标题。

    > 同一条河被不同的人读成不同的路线。
    > 调查表需要容纳这种差异，同时清楚说明每项观察发生的位置。
  MD
    ## 第三册：回到地图

    午后把纸本记录与电子底图叠在一起，先对齐桥梁，再寻找移动过的栏杆。地图上看似很直的一段路，走起来却有两处缓坡和一段碎石。调查员将“可以通行”与“适合推行小车”分开描述，让阅读者能够根据自己的条件作判断。

    日本語の見出し、한국어의 짧은 문장，以及中文的长说明共同结束这一册。最后一张便签写着：保留观察原话，保留测量单位，也保留尚未确认的空白。下一次来到河边时，空白会成为明确的问题，而不是被漂亮措辞掩盖的遗漏。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    石桥东侧 | 桥面清扫后露出两种颜色的石板，浅色部分并不表示较新的修补。记录员沿接缝拍照，并把照片编号写在草图旁边。复核时先问施工记录，再讨论颜色差异，避免把眼前印象误当成可靠年代。附近商户提供的说法也单独保留。
    旧闸台阶 | 水痕在第三层台阶处中断，但这不等于当天水位曾经到达那里。有人提醒，前一晚清洗过栏杆，水流可能来自清洁作业。调查笔记因此增加来源一栏，把直接测量、旁人转述和暂时推测写成不同句子，方便下一班逐项核对。
    南岸树荫 | 树冠遮住一部分指示牌，从路口走来的人需要停下才能看清。建议不是立即更换全部标识，而是先记录接近方向、遮挡高度与一天中光线变化。读者沿着段落能够还原观察过程，而不必只相信一句“这里看不见”的评价。
    北岸驿站 | 驿站门口写着中文、かな与한글的开放时间，三块牌子的更新时间却不一致。工作人员把确认过的时间填入纸表，同时保留旧牌照片。这份记录说明了哪项信息可以使用、哪项仍待确认，避免在汇总时让三个不同版本相互覆盖。
    碎石转弯 | 转弯处的碎石向低处聚集，雨后会形成一条窄沟。测量员从两个方向缓慢经过，分别记下轮子偏移的位置。文字描述紧跟观察编号，不用夸张形容代替尺寸，也不把一次通过的经验推广成所有天气下都成立的判断。
    步道接缝 | 新旧路面之间存在细小高度差，远看几乎不能辨认。调查组放下直尺测量，再请另一人独立复读刻度。记录中同时出现毫米单位 mm 与中文说明，使数字能够回到具体位置，而不是成为脱离背景的一串结果。
    河畔公告 | 公告栏里夹着旧活动通知和新的维护说明，标题样式相近，容易被当成同一时间发布。记录员按日期重新抄录，但不替原作者改写内容。汇编中注明原件顺序，既让读者看懂时间，也让后续人员知道现场曾经怎样展示。
    返程路线 | 回程选择另一岸并重新编号，防止同名路口被误认为同一观察点。两册记录在桥头相互校对，确认距离单位和方向描述一致。最后留下的问题是夜间照明，而不是凭白天的顺畅通行推断夜里也同样清楚。
  ROWS
}

CASES << {
  id: '03-graphemes', title: 'A lantern festival caption desk',
  features: %w[emoji grapheme-clusters zwj skin-tones flags variation-selectors combining-marks nested-lists], layout: :bullets,
  sections: [<<~'MD', <<~'MD'],
    # A lantern festival caption desk

    志愿者把节庆照片的说明写成可读的句子，再决定是否添加图标。灯笼的颜色不能代替入口名称，庆祝表情也不能代替实际时间。这一册记录字幕编辑怎样处理字素：眼睛看到的一个形状，可能由多个 Unicode 码点组成，光标、换行与选区都需要尊重这种组合。

    ## 人物与动作

    值班成员依次标为 👩🏽‍💻、🧑🏾‍🔧、👨‍👩‍👧‍👦、🧑‍🤝‍🧑 和 👩‍🚒。标签前后都有正常文字，不能因为组合较长就让邻近行消失。旗帜 🇨🇳 🇯🇵 🇰🇷 🇺🇳 对应说明语言的试验样本，不表示观众国籍。手势 👍🏿 与 👍🏻 放在一句话中，提醒校对者保留肤色修饰。

    - 入口标记：🏮，后接完整入口名称。
      - 摄影登记：📷，后接工作人员姓名。
      - 休息区域：☕，后接开放时间。
    - 紧急联络使用可读文字，不依赖表情组合表达。

    ## 看起来相似的字

    café 与 café 同列，Å 与 Å 同列，naïve 与 naïve 同列。键帽 1️⃣ 2️⃣ 3️⃣ 不是普通数字后随意叠加的装饰。心形 ♥︎ 与 ♥️ 使用不同呈现选择，编辑保留来源，不用查找替换把所有形式改成一种。连续样本为：👩🏽‍💻👨‍👩‍👧‍👦🏳️‍🌈👍🏿1️⃣；其前后仍有可以正常断行的正文。
  MD
    ## 熄灯后的复核

    编辑把已发布说明按顺序读给没有看照片的同事听。同事能够复述地点、动作和时间，才说明文字承担了基本信息。表情符号提供语气，却不负责补齐被省略的关键条件。最后的交接单仍用普通句子写下谁保管设备、谁归还号码牌。

    一行样本以家庭 👨‍👩‍👧‍👦 开始，以握手 🫱🏽‍🫲🏿 结束，中间穿插中文标点、Latin words 与 é。窄屏上每次换行的位置可以不同，组合内部的视觉关系仍应完整。这里没有把字符计数当作宽度估计，实际呈现才是复核的对象。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    入场说明 🏮 | 入口图标后跟北门服务台的完整名称，避免观众只记住一个红色形状。校对时先隐藏图标阅读句子，再恢复图标检查换行。若两种阅读方式都能明确指出集合位置，这条说明才有足够的信息承担现场引导。
    志愿者 👩🏽‍💻 | 人员标签保留职业与肤色组合，不在组合内部插入编号或加粗符号。交接记录使用实际姓名，图标只作辅助识别。编辑从段首拖动选区到句末，确认组合旁的标点和后续普通文字都参与同一段落的排版。
    家庭合影 👨‍👩‍👧‍👦 | 照片说明不根据人物外貌猜测关系，而是采用参与者确认过的称呼。家庭图标作为试排样本单独保留，与真实身份记录分开解释。长说明接在图标后自然折行，下一行仍然能够看出同一句话尚未结束。
    多语问候 🇺🇳 | 问候卡片列出语言名称和阅读方向，旗帜并不充当语言的唯一标识。编辑请不同语言的参与者检查文本，把意见写成可追踪的修改项。缩小窗口后重新读一遍，确认编号没有与紧邻的组合字符混成不明符号。
    点赞回执 👍🏿 | 回执先写设备已归还，再用手势表达感谢。肤色修饰的视觉宽度不能靠码点数量预测，编辑观察实际换行效果。整句包含时间、对象和经办人，即使读者不使用这类表情，也能理解回执对应的工作。
    编号键帽 3️⃣ | 集合点仍写作第三集合点，键帽只在旁边辅助匹配地图。连续编号排在短句中，后接一段较长解释，观察组合在行尾是否完整。校对者特别记录复制后的文字，而不是只凭截图判断信息是否仍然存在。
    心形呈现 ♥️ | 纪念卡同时保留文本心形与彩色心形，作为来源差异的一部分。编辑不以某台设备的外观替代全部平台的结果，说明文字采用中性描述。两种呈现前后的空格来自作者意图，不由宽度补偿临时插入。
    收工握手 🫱🏽‍🫲🏿 | 收工记录把握手放在确认句之后，句中仍明确列出钥匙与电池的交接对象。组合较复杂时更需要检查相邻行的高度和裁切范围。次日复核从原文开始，避免在重复转存中把不可见连接符悄悄丢掉。
  ROWS
}

CASES << {
  id: '04-rtl', title: '双向文字资料室的目录工作',
  features: %w[rtl arabic hebrew bidi mixed-latin numbers links blockquotes], layout: :quotes,
  sections: [<<~'MD', <<~'MD'],
    # 双向文字资料室的目录工作

    资料室收录来自不同书写传统的便签。整理员不把视觉顺序直接当成存储顺序，而是保留原文，并用中文解释其用途。下列阿拉伯语与希伯来语句子是本册自写的短说明，夹在拉丁编号和中文段落之间，用来观察双向文本的自然排版。

    ## 阿拉伯语工作卡

    هذا دفتر للقراءة الهادئة. نكتب اسم المكان ثم نراجع رقم الصفحة. في الصباح نفتح النافذة ونرتب الأوراق على الطاولة. كل بطاقة تحمل تاريخا واضحا ووصفا قصيرا للمحتوى.

    卡片编号 ARCH-27，页码 128，日期 2026-11-11。原文补充：الرف A-12 قريب من الباب، والملف رقم 204 موجود في الصندوق。标点、数字与 Latin 代码在同一段落相遇，整理员依内容核对，不用额外空格拼出某种固定画面。

    ## 希伯来语索引

    זהו חדר לקריאה ולעבודה שקטה. כל דף מקבל שם ברור ומספר קבוע. אנחנו בודקים את הסדר לפני שמחזירים את הספר למדף. ליד החלון יש מקום לרשום הערות קצרות.

    > دفتر الملاحظات على الطاولة، وليس داخل الصندوق.
    > 旁注说明这句话用于区别桌面材料和箱内材料，编号 BOX-03 另行记录。

    [Open the index](https://example.org/archive?room=4&language=ar) 的链接文字使用 Latin，随后继续写中文；另一条 [קטלוג הקריאה][catalogue] 则使用希伯来语标签。
  MD
    ## 交接与归档

    每张卡片同时保存标题与来源编号。标题可能从右向左阅读，编号仍需与目录一致，二者不能靠复制屏幕上的外观顺序重新录入。整理员逐项比较文字，再检查段落与引用之间是否有清楚边界。

    شكرا لكل من راجع هذه الأوراق. תודה לכל מי שקרא את ההערות. 这两个短句放在同一收尾段落，后面紧跟中文说明和编号 END-CARD-7。最后的普通文本哨兵位于新的段落，不嵌进链接、引用或代码。

    [catalogue]: https://example.org/catalogue "Reading catalogue"
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    书架 الرف A-12 | 书架代码按目录输入，阿拉伯语名称保留作者的逻辑字符顺序。整理员把卡片与实际位置一同核对，随后在中文说明里注明确认人。遇到括号和冒号时先检查原文，再观察显示，避免为了视觉位置而改动信息。
    索引 מדף B-8 | 希伯来语索引旁放一条普通数字编号，两个字段在正文中连续出现。校对者从句首开始阅读并复制完整句子，确认导出的文本仍有合理顺序。照片只帮助定位纸张，不能取代可搜索的原文记录和编号。
    日期 2026-11-11 | 日期采用一致的数字格式，周围说明允许不同书写方向共存。工作人员不根据一个标点在屏幕上的位置推断日期归属，而是读完所在句子。中文汇总特别说明时间来源，防止不同材料的收件日期与编写日期混淆。
    题名 دفتر صغير | 题名先按原文记录，再另写检索用描述，不把翻译直接覆盖原字段。描述中的 Latin 代号与阿拉伯语短语共享一段文字，需要逐句核对。新成员可以通过来源编号找到原件，理解为何两种语言用了不同长度的表达。
    借阅卡 כרטיס | 借阅卡的姓名、期限和资料编号分别核实，不能只看一行是否整齐。正文保留一段希伯来语短说明作为方向样本，后接中文解释。复印和扫描产生的排序错误在目录之外记录，避免让一次技术处理改变原始内容。
    箱号 الصندوق 204 | 箱号写成明确可检索的字符串，与叙述句里的数字共同出现。整理员检查数字是否仍属于正确的名词，并确认链接文字没有吞掉句末标点。搬迁后重读记录，从文字找到箱子，再从箱子反查文字，形成一次完整复核。
    引文 שלום | 引文保留原句，中文解释另起一句并说明所指对象。对齐方式不用于判断语言是否正确，内容检查由熟悉语言的人完成。记录员将不确定词标在工作表里，正式长文保留已核实内容，让阅读路径连续而清楚。
    归档 فهرس | 归档完成后比较检索结果与纸本顺序，确认标题、编号和日期彼此对应。多语混排造成的视觉差异需要实际观察，不能靠字符数量估计。最终记录说明谁复核了哪张卡，并让下一次修改能够找到原来的依据。
  ROWS
}

CASES << {
  id: '05-headings', title: '坡地地质步行手册',
  features: %w[headings h1 h2 h3 h4 h5 h6 setext thematic-breaks paragraphs], layout: :headings,
  sections: [<<~'MD', <<~'MD'],
    # 坡地地质步行手册

    这份手册从一条普通坡路展开，逐步缩小到一块可触摸的石面。标题层级表达问题之间的关系，字号并不代替观察。读者沿大标题找路线，沿小标题找具体记录，再回到正文理解每项判断的依据。

    ## 一、路线与边界

    坡脚、坡腰和平台是三个观察区域。它们按步行顺序排列，却不代表地层年代。走访者先画出地面边界，再区分自然露头和后期铺设的石材，避免把路面的装饰纹理写成地质结论。

    ### 一点一、坡脚的露头

    露头下缘覆着薄土，雨后颜色更深。观察时记录光线、湿度与表面状态，不把颜色变化直接解释为成分变化。测量方向写在图旁，读者可以据此重新定位。

    #### 一点一甲、局部纹理

    纹理在半掌大小范围内连续，超出这一区域后被修补材料打断。局部照片应该有比例参照，正文也应交代照片没有展示的范围。

    ##### 一点一甲之二、放大观察

    放大镜帮助看见颗粒边缘，同时缩小视野。观察员把放大后的特征与肉眼所见并列，提醒读者不要把一个小样本推广到整面坡地。

    ###### 一点一甲之二附、最小记录单元

    最小记录仍是一段完整说明：在哪里、看到什么、怎样确认、有什么限制。标题再细也不能省去这些条件。

    平台观察索引
    ============

    另一种一级标题来自下划线形式。这里继续同一主题，观察其后段落是否保持合理间距。

    返回路线
    --------

    下划线形式的二级标题后先给短句，再给长段。短句说明转弯。长段解释为什么路线在平台处折回，而不是继续进入尚未确认通行条件的施工区域。
  MD
    ---

    ## 二、把观察带回室内

    室内复核先整理位置，再比较纹理描述。不同观察者可能使用不同词语，这不是立即合并段落的理由。保留分歧可以帮助下一次走访提出更好的问题；若要统一用词，也应说明统一之后保留了哪些含义。

    ### 总结的尺度

    最后的结论对应本次路线和本次条件。它不声称解释整个地区，也不把缺少证据的空白写成确定事实。标题到这里收束，读者仍能从任意一段回到具体观察点。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    坡脚定位 | 从入口向上数第三段护栏可以找到露头，但护栏可能更换，因此记录还包括相邻排水口与转角关系。两种定位线索互相补充，既照顾现场寻找，也照顾多年后的复核。观察编号始终与完整段落一起保存。
    颗粒方向 | 颗粒排列只在局部清楚，观察员用短线标记可见方向，而不把整张照片铺满推测箭头。正文说明哪些线来自直接观察，哪些方向仍有疑问。复核时先对照原图，再讨论是否需要更近距离的补拍。
    表面湿度 | 湿润处颜色较深，干燥处反光较强，两种状态可能让同一材料看起来不同。记录把天气和拍摄时间放在一起，并在下一次晴天重看。这样读者可以理解变化来自观察条件，还是确实来自表面特征。
    修补边缘 | 水泥修补覆盖一部分旧表面，其边缘比原有纹理更直。调查员明确标注人工区域，不把边缘的整齐程度用作自然结构证据。说明文字接着描述可见范围，保留未被覆盖部分之间的实际空间关系。
    平台排水 | 排水口周围堆积细砂，坡面其他位置却较干净。记录员先画出流水可能经过的方向，再把它作为待核实的问题。一次雨后照片能够提出线索，却不能单独说明长期变化速度和所有季节的情况。
    石阶断面 | 石阶断面来自施工切割，和自然风化表面有明显差别。两者都值得观察，但应采用各自合适的解释。手册把切割痕迹写入正文，免得后来读者把规则线条当成天然层理，从而沿错误方向继续分析。
    遮挡范围 | 植被遮住的部分不在本次描述之内，记录员不会为了补全图形而想象延伸。标题提示局部范围，正文交代遮挡的位置。下一次调查若清楚看到该区域，可以新增记录，并保留本次资料形成时的视野限制。
    返程复核 | 返程从相反方向看坡面，一些先前明显的纹理变得难以辨认。光照和视角的差异被写进同一观察编号，帮助读者理解为何照片不完全一致。结尾只列出已确认事实，把仍需检验的解释留作下一次问题。
  ROWS
}

CASES << {
  id: '06-nested-tasks', title: '温室换季的交接清单',
  features: %w[nested-lists task-lists ordered-lists unordered-lists loose-lists tight-lists blockquotes], layout: :tasks,
  sections: [<<~'MD', <<~'MD'],
    # 温室换季的交接清单

    换季工作从确认边界开始：哪些床架仍在使用，哪些区域暂停进入，哪些工具已经清洗。清单里的勾选表示本班已经核对，不表示这件事以后永远不需要再检查。每个任务都带有具体对象，交接者可以从列表走回现场。

    ## 一、开班检查

    1. 打开通风记录本。
       - 核对昨天的关闭时间。
         - [x] 记录北窗位置。
         - [ ] 复查南窗卡扣。
       - 抄下今天使用的温度计编号。
    2. 检查操作通道。
       - [x] 移走临时水桶。
       - [ ] 重新标记湿滑区域。
         1. 先确认渗水来源。
         2. 再决定是否需要维修。
            - 把照片编号写进任务记录。

    ## 二、工具盘点

    - [x] 剪刀归还工具架。

      刀口清洁与数量核对是两项工作，登记时都要注明经办人。工具摆在原位并不能证明已经完成清洗，纸面记录也不能代替实物检查。

      > 借出的工具需要登记去向。
      > 下一班应能根据记录联系到具体使用人。

    - [ ] 软管收卷后检查接口。
      - 接头无裂纹。
      - 密封圈没有遗失。
      - 放回架前排净积水。
    - [x] 空托盘分层码放。

    ## 三、连续任务

    以下任务按实际交接顺序排列，编号不表示风险高低。子项解释核对依据，让一项勾选具有可以复查的内容。
  MD
    ## 四、闭班回读

    闭班时从最后一项向前核对，检查所有未完成事项是否说明原因。可延后的任务写明负责人与复查时间；必须立刻处理的问题则在现场完成移交。清单的价值不在于每个方框都被填满，而在于下一班能够准确接手。

    1. [x] 记录本留在入口桌上。
    2. [ ] 维修通知等待值班负责人签收。
       - 核对通知对象。
       - 核对具体位置。
    3. [x] 入口照明已经关闭。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    北窗铰链 | 开窗前先观察铰链有没有受力偏斜，再缓慢移动到记录中的位置。若阻力与上一班不同，停止操作并注明发现时间。任务完成意味着这次检查已有依据，不应把一次顺畅开启写成长期无需维护的结论。
    育苗托盘 | 托盘按批次分开，空盘和已播种盘不得只靠摆放方向区分。交接者读出标签，接班者核对实物，再把有疑问的批次留在单独区域。记录保留原始编号，避免临时重编号让前后两班无法对照。
    滴灌接头 | 接头外表干燥并不能说明运行时不会渗水，需要在正常供水条件下观察。检查结束后记录开启时长与所用支路，方便复查同样的位置。若发现水滴，先明确接口再安排维修，不在清单中只写笼统的漏水。
    遮阳布边 | 遮阳布边缘有一处折叠，影响的是局部光照而非整间温室。工作人员先拍照标位，再记录调整前后的状态。下一班根据同一参照点复查，不必依赖某个人记得布边最初在哪里。
    标签墨迹 | 部分标签被浇水溅湿，字迹仍能辨认但可能继续褪色。补写时保留原标签并注明依据，不能凭相邻托盘推定品种。交接记录把确认来源写清楚，让后续发现差异时仍有可以追溯的线索。
    通道宽度 | 临时推车占用一段通道，搬走后还需确认地面没有遗留绳索。清单按实际经过的方向描述位置，既方便现场寻找，也方便与照片对应。记录员完成复查后再勾选，避免清理动作与确认结果被混为一项。
    温度记录 | 两支温度计的读数略有差异，工作人员分别记下编号和放置位置。没有校准依据前不选择一个看起来更合理的数值覆盖另一个。长文说明读数发生时的通风状态，让接班者理解差异可能来自环境条件。
    备用钥匙 | 备用钥匙由指定人员保管，清单只记交接对象和封袋编号。核对封袋后再登记时间，避免先签字后寻找实物。闭班复读这一项时同时检查入口状态，使纸面移交与现场责任保持一致。
  ROWS
}

CASES << {
  id: '07-quotations', title: '社区电台的一次口述整理',
  features: %w[blockquotes nested-blockquotes lazy-continuation lists-in-quotes paragraphs thematic-breaks], layout: :quotes,
  sections: [<<~'MD', <<~'MD'],
    # 社区电台的一次口述整理

    电台保存的不是一段没有背景的声音，而是人在特定时间作出的叙述。整理员把主持提问、受访原话和编辑说明分开，既让读者跟上谈话，也让每句话的来源清楚。引用层级在这里表示转述关系，不表示谁的意见更有分量。

    ## 开场录音

    > 主持：你还记得第一次来这间录音室是什么时候吗？
    >
    > 受访者：我先记得门口的告示，再记得桌上的旧耳机。日期是后来查记录才确认的。
    >
    > > 编辑补记：来访登记表写着六月十七日。
    > > 这条材料说明登记日期，不能独自证明所有叙述发生在同一天。
    >
    > 受访者继续说，房间比想象中安静，但窗外仍能听到修路的声音。

    非引用段落回到编辑视角：录音里确实有短促的机械声，可是无法仅凭声音确定施工位置。文字稿因此保留受访者的说法，并把可核实事实写在旁边，不替原话增加确定性。

    ## 一段保留自然延续的引用

    > 受访者：我把第一张节目单夹在笔记本里。
    后来翻出来时，纸边已经卷起，但节目名称仍然清楚。

    这一段的第二源行延续前面的引用段落。段落结束以后，编辑再单独补充节目单的保存情况。

    > 核对材料包括：
    > - 录音文件的开始时间。
    > - 当天节目单的印刷日期。
    >   - 原件上的手写修改。
    >   - 档案袋里的复印版本。
    > - 受访者后来确认的补充说明。
  MD
    ---

    ## 收束访谈

    > 主持：还有什么是文字稿容易漏掉的？
    >
    > 受访者：停顿。有些停顿是想不起日期，有些只是因为我在听窗外的声音。
    >
    > > 编辑：在可读性与忠实之间作选择时，应先说明采用了怎样的整理规则。

    最后一次回听没有消除所有疑问，却让疑问有了明确位置。节目组把修订日期写进档案，保留上一版文字稿。这样后来的读者能够理解材料如何形成，而不是只看到一个似乎从未变化过的最终版本。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    门口告示 | 受访者把告示颜色记成浅绿，照片却因褪色看起来接近灰色。编辑分别描述记忆与现存照片，不要求其中一项必须覆盖另一项。引用结束后用普通说明交代差异，让读者知道材料之间存在距离。
    桌上耳机 | 耳机型号在原话中没有出现，档案员通过资产表找到可能的型号范围。文字稿不把这个推测塞回受访者嘴里，而是另写编辑备注。核对表保留资产编号，方便下一次找到设备照片时继续确认。
    节目单日期 | 节目单上的印刷日期早于播出日期，两者对应不同生产环节。整理员读出原件上的数字，再查播出日志，不把较早日期当成访谈记错的直接证据。原话与考证说明之间留出段落边界，便于读者分辨。
    窗外声音 | 背景声在录音中持续数秒，受访者把它认作修路设备，但无法从文件独立确认。编辑保留这层限制，并记录声音出现的时间点。将来若找到施工资料，可以增加注记，而不必修改当事人的原始表达。
    姓名称呼 | 访谈里有正式姓名，也有熟人之间的简称。第一次出现时交代二者关系，后续仍保留谈话语气。整理员不为了统一版式把全部称呼替换成一种形式，避免丢失谈话对象和人际距离的细节。
    时间停顿 | 说到具体月份时，受访者停顿较长，随后自行修正。文字稿保留修正过程的必要部分，并在规则说明中解释删去重复语气词的做法。这样读者能看到记忆形成的过程，同时不必逐字穿过所有无意义重复。
    材料补交 | 受访者后来送来一张照片，补充说明了桌子摆放的位置。编辑将它记为访谈后的新增材料，不假装录音当天已经掌握。引用仍按原顺序排列，补充信息放在对应段落后，让证据的时间关系清楚可查。
    发布回读 | 发布前把整理稿交给受访者回读，修改意见分别标为事实修正与表达调整。涉及原话含义的改动需要再次核对录音，不能只以句子是否流畅作判断。归档时保存修改依据，给后续使用者留下理解过程的入口。
  ROWS
}

CASES << {
  id: '08-inline-html', title: '修复工作台的材料说明书',
  features: %w[emphasis strong strikethrough inline-code html-sub html-sup html-u nested-inline], layout: :prose,
  sections: [<<~'MD', <<~'MD'],
    # 修复工作台的材料说明书

    工作台上摆着纸样、量杯与一张逐次修订的说明书。说明书把视觉强调用于提示阅读关系：*斜体*标记需留意的条件，**粗体**指出记录字段，~~删除线~~保留已经废弃的措辞。样式不取代完整句子，每项判断仍要写出对象和依据。

    ## 材料标签

    水样标作 H<sub>2</sub>O，储存面积标作 12 m<sup>2</sup>，第 3<sup>rd</sup> 次复核则在旁边写完整中文名称。这些是普通行内 HTML 的下标与上标，不使用公式语法。<u>需要重新确认的标签</u>保持下划线，后面紧跟说明原因的正常文字。

    一句完整记录可以同时包含 **关键字段与 *局部提醒***、*含有 **强调对象** 的条件*，以及 `batch_id` 这样的代码名称。正文继续到行尾，再自然折行，使样式切换发生在真实长段落内部，而不是每种样式独占一行。

    ## 修订痕迹

    原记录写着~~样品已经完全稳定~~，复核后改为**本次条件下未观察到继续变化**。后一种表达限制了结论范围，也保留了实验条件。另一处写作 <u>复读批次编号</u>，因为手写的 O 与数字 0 容易混淆；这里的下划线是文本表现，不应被误认为链接。

    ### 工作台边的一句话

    **仔细观察 *并且完整记录* 才能解释差异。** 样式结束之后，普通正文继续说明量杯刻度、光源方向与操作次序。没有哪一种强调能够让缺失的背景自动回来，所以记录员始终先写清事实，再决定是否需要强调。
  MD
    ## 收纳说明

    量杯清洗后倒置，纸样按编号归档，修订稿与旧稿分别保存。<u>归档位置必须可复查</u>这条要求在正文里出现，不依赖颜色区别。编号 `sample_08` 与下标 H<sub>2</sub>O 相邻时，也应保持各自完整的行内边界。

    收尾处再次读出普通文字、*斜体词组*、**粗体字段**、~~旧称呼~~和 8 cm<sup>2</sup>。这串样本之后仍有解释句，检验样式是否及时结束。下一页从新的段落开始，工作台记录至此完成。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    **纸样边缘** | 边缘卷曲在侧光下更明显，正面照明却容易忽略。记录先说明光源位置，再写观察到的形态。*局部变化*不等于整张材料失效，修复员把结论限制在看见的区域，并为下一次复查留下同样的参照点。
    H<sub>2</sub>O 标签 | 水样瓶上的标签需要同时核对名称和批次，不能只看熟悉的化学写法。下标属于行内文字的一部分，正常句子在其后继续。记录员读完整张标签再落笔，避免视觉上的醒目内容遮住真正需要确认的编号。
    12 m<sup>2</sup> 区域 | 面积说明对应工作区边界，现场实际摆放不一定占满这个范围。上标只表达单位，不承担解释边界的工作。文字随后写明测量起点、障碍物和可使用通道，让接班者能够从一句话回到实际空间。
    <u>复核刻度</u> | 量杯边缘有浅色刻度，在某些角度很难看清。复核时换一个观察方向，并记录读取条件。下划线提醒读者留意这一步，却不表示已经完成检查；任务状态仍需由经办人和时间记录明确说明。
    `batch_id` 字段 | 批次字段采用固定拼写，与纸本标签逐字对应。代码样式使字段容易辨认，周围的中文继续解释它来自哪张表。若旧表字段不同，应记录映射关系，不能直接改掉历史材料使它看起来从来一致。
    ~~自动稳定~~修订 | 原来过于绝对的措辞保留为删除痕迹，新说明补上观察时长与环境条件。读者因此能够知道判断为何改变。编辑不把删除线当成错误已经彻底解决的证明，复查计划仍写在随后的完整句子里。
    ***重复观察*** | 重复观察强调方法一致，而不是要求结果一定相同。记录员沿用同样光源、角度和放置时间，再比较前后描述。嵌套强调在句中出现并及时结束，后面普通文字继续说明不同结果可能来自哪些条件。
    **归档 *位置*** | 位置由柜号、层号和档案袋号共同确定，缺少任何一项都可能造成寻找困难。记录把三者写成普通文字而非只画图示。样式帮助扫描字段，完整叙述则解释归档依据，二者共同支持下一次交接。
  ROWS
}

CASES << {
  id: '09-entities', title: '字符校样员的转义练习簿',
  features: %w[entities numeric-entities escapes escaped-punctuation literal-html inline-code code-spans], layout: :numbered,
  sections: [<<~'MD', <<~'MD'],
    # 字符校样员的转义练习簿

    校样员每天会遇到两种看起来相同却来源不同的文本：作者想显示的字符，以及标记语言用来控制结构的字符。这本练习簿把二者放回句子，要求读者根据上下文分辨。正文中的 &amp; 表示连接符，&lt; 与 &gt; 表示尖括号，&quot;引号&quot;与 &apos;单引号&apos; 仍然服务于一句完整的话。

    ## 实体不是装饰

    数字实体 &#65;、&#x42; 和 &#20013; 应当形成普通可见字符。版权样本 &copy;、注册样本 &reg; 与不换行空格 A&nbsp;B 分别出现在解释句中。二次转义的 &amp;lt; 保留另一层含义，不能在一次渲染里被无限解码成结构标记。

    ## 标点保留原样

    \*这不是斜体\*，\_这也不是下划线强调\_，\# 这一段并非标题。\[方括号\]不会自动成为链接，\> 这个符号不打开引用。反斜杠本身可写作 \\，而文件路径在代码中写为 `C:\\drafts\\proof.txt`，用于观察普通转义和代码内容的区别。

    字面 HTML 用 &lt;panel&gt;note&lt;/panel&gt; 表达，它描述一个字符串，不要求浏览器创建元素。代码跨度里则保留 `<panel>note</panel>`，其中的尖括号不应改变段落结构。含反引号的代码使用双重分隔：`` a `quoted` word ``，前后仍有普通文字。

    - 列表内容显示竖线 a\|b。
    - 列表内容显示感叹号 \! 与圆括号 \(draft\)。
    - 列表内容显示波浪号 \~，而 `&amp;` 在代码内保留源写法。
  MD
    ## 装订前的最后核对

    练习簿没有把所有尖括号替换成同一种来源。作者要显示 `&lt;` 这五个字符时，需要代码跨度；作者要显示一个小于号时，可以使用 &lt;。这两种要求在画面上有明确区别，校样时必须回到原句判断。

    结束段再次并列 &amp;、&#38;、&#x26;，它们在正文中指向同一个可见符号。随后写上 \*保留星号\* 与 **真正强调**，让最后一页也有足够的邻接条件检查样式边界。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    &amp; 的连接作用 | 商店名称包含连接符，资料字段也用它连接两个条件。校对者先确认作者想表达哪个名字，再检查实体解码后的可见结果。不能因为相同符号出现在不同语境里，就把所有源字符串统一替换成一种写法。
    &lt; 的字面含义 | 说明书使用尖括号表示占位字段，这些字段应当作为文字展示。编辑在正文和代码跨度中分别试排，确认读者不会误认为内容消失。若需要比较源写法与显示结果，就用完整解释句交代二者关系。
    &#x42; 的数字形式 | 十六进制实体用于验证字符解码，周围段落则保持自然叙述。校对者记录实体对应的字符，不把编码形式本身当作排版宽度。原始资料保存源文本，以便未来改变显示系统时仍能复查处理过程。
    A&nbsp;B 的连接边界 | 不换行空格把两个短字段保持在一起，适合观察窄列中的行尾行为。说明文字继续提供普通断行机会，避免整段都成为不可拆分的一行。编辑比较这处连接与普通空格的差异，并保留作者原先的意图。
    \*字面星号\* | 星号在此属于待展示内容，不应该打开斜体。校样员读到转义字符后继续检查句末，确认样式没有延伸到下一段。源文本和显示文本分别核对，既检查符号出现，也检查它没有意外改变邻近文字。
    `&amp;` 源串 | 代码跨度展示实体的源写法，读者应当看到包含分号的完整字符串。正文随后说明它在普通文本中的用途，让两种展示互相参照。校对不依赖搜索截图中的单个符号，而是把整句内容复制出来再次确认。
    &amp;lt; 的层次 | 二次转义只应解开当前一层，让剩余内容继续作为文字存在。编辑用它说明资料经过不同导出步骤时可能出现的情况。观察结果与源文件并列保存，避免重复处理时把原本安全的示例变成结构标签。
    \[保留括号\] | 括号只是手写备注的一部分，后面没有链接目标。转义练习同时保留正常链接样式的对照，帮助发现误解析。长段落跨过多次折行后仍回到普通文本，段落末尾没有悬挂的标记影响后续标题。
  ROWS
}

CASES << {
  id: '10-links', title: '步行档案的链接地图',
  features: %w[links reference-links collapsed-reference shortcut-reference link-titles autolinks images], layout: :bullets,
  sections: [<<~'MD', <<~'MD'],
    # 步行档案的链接地图

    一份路线档案同时需要当前位置和资料来源。链接把读者带到另一处材料，链接文字则要先解释那里有什么。档案员使用保留域名作为离线排版样本，测试不依赖外网响应，也不要求下载网页内容。

    ## 从入口开始

    [入口登记](https://example.org/walk/entry "入口与开放时间") 使用行内目标；[旧地图][old-map] 使用引用目标；[survey notes][] 使用折叠引用；[catalogue] 使用快捷引用。四种写法出现在同一段落，让读者通过文字理解目的，而不是通过源文本形式判断重要程度。

    一个较长的链接文字是[沿着北岸缓慢前行并在第二座桥前核对街道名称](https://example.org/walk/north?edition=3&view=compact)。后面继续普通说明，检验链接在多行之间的边界。另一个目标含有括号：[archive edition](<https://example.org/archive/edition(2026)>)，其尖括号限定的是地址，不应被当作正文显示。

    自动链接 <https://example.org/walk/index> 和邮件样本 <reader@example.org> 旁边都有正常标点。引用名称使用大小写不同的 [OLD MAP][OLD-MAP]，仍指向同一份定义。目录的链接目标在文末给出，便于逐段读取时观察后定义的解析。

    ![Fixture image](images/fixture.png)

    图片只引用本地夹具，显示文字固定为 Fixture image。这一页不写网络图片地址，也不在生成过程中创建图片，资源由并行的参考页面工作提供。
  MD
    ## 回到资料来源

    路线说明中的每个链接都附着在一段可读叙述上。即便没有点击，读者也能知道档案对象与使用目的。编辑复核时比较链接文字、地址和标题，防止漂亮的标签遮住指错目标的问题。

    [old-map]: https://example.org/maps/old?sheet=27&scale=1 "Old map sheet 27"
    [survey notes]: https://example.org/notes/survey "Survey notes"
    [catalogue]: https://example.org/catalogue
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    [路口记录][old-map] | 路口记录同时指向旧地图与现场说明，编辑先确认读者需要哪一种材料，再选择具体标签。引用定义集中在文末，正文仍然保持自然阅读顺序。链接换行之后，后续标点和普通文字应当继续留在所属段落中。
    [桥梁索引][catalogue] | 桥梁名称经历过变更，目录保留旧名与现名的关系。链接文字写明索引用途，目标则指向对应资料页。校对者按名称查回来源编号，避免把同名桥梁当作同一对象，也避免在复制时丢掉查询参数。
    [调查笔记][survey notes] | 调查笔记不是最终结论，里面包含待核实问题与现场草图。正文明确交代材料性质，让读者在打开链接之前就理解其限制。页面标题与链接标题可以不同，但都应准确描述这份材料包含的内容。
    [南岸转角](https://example.org/walk/south) | 南岸转角在现场有两个相近入口，链接说明因此增加参照建筑。编辑不靠地址字符串的长短判断信息质量，而是核对具体对象。窄屏上较长的链接文字可以折成多行，读者仍应能看出它覆盖了哪段叙述。
    [开放时间](https://example.org/time?site=walk&day=6) | 时间信息可能更新，静态档案只记录本次查看时的版本。样本地址用于验证排版和实体处理，并不承担实时查询。正文给出完整日期和来源描述，让未来的读者不会把一份历史记录误当成当前公告。
    [材料清单][catalogue] | 材料清单包含纸图、访谈和测量表，链接文字不应笼统写成点击这里。编辑根据读者此刻的问题选择具体名词，正文再解释各项材料的关系。引用目标只定义一次，减少不同段落中重复输入地址造成的差异。
    [回程路线][old-map] | 回程路线与来程方向相反，地图上的同一编号仍指向同一位置。编辑保留编号并改写方向说明，让读者能够来回核对。链接文字包含必要背景，避免只凭页面里一条无说明的箭头推测该走向哪里。
    [档案入口][catalogue] | 档案入口列出版本和修订时间，正文说明本次采用哪一版。即使离线查看无法打开目标，读者也能根据标签理解材料来源。收尾时再次核对引用定义，保证没有拼写差异让原本有效的标签退回字面文本。
  ROWS
}

CASES << {
  id: '11-images', title: '展陈摄影的本地图片册',
  features: %w[images html-image explicit-image-size image-reference linked-image local-assets captions], layout: :prose,
  sections: [<<~'MD', <<~'MD'],
    # 展陈摄影的本地图片册

    图片册记录一间小展室的布置过程，文字解释拍摄位置，图片提供稳定的视觉参照。所有图像都来自同一个本地夹具，不通过外网读取。重复使用相同资源是为了隔离排版差异：普通图片、显式尺寸图片与链接图片应该遵循各自的文本结构。

    ## 一、未指定尺寸的插图

    ![Fixture image](images/fixture.png)

    第一张图前后都有长段说明。编辑先读墙面标识，再从入口方向观察展板，最后记录观众可能停留的位置。图片下的文字是普通段落，不依靠额外图注扩展功能。读者可以在离线环境按相对路径找到同一份资源。

    ## 二、指定显示尺寸的插图

    <img src="images/fixture.png" width="160" height="96" alt="Fixture image">

    显式尺寸给出宽160、高96，单位为页面中的显示像素。这里不改变图像文件本身，也不把图像尺寸当成段落高度。后面的说明继续介绍照片与测量位置的对应关系，观察图像与正文之间是否保留稳定的间距。

    ## 三、引用形式与链接形式

    ![Fixture image][local-picture]

    [![Fixture image](images/fixture.png)](https://example.org/exhibition/record)

    引用形式把资源路径放到定义中；链接形式让图片同时作为档案入口。两者都不请求远程图片，链接目标只用于形成可点击结构。小图出现在长篇中部时，前后的段落仍应保持正常阅读顺序。
  MD
    ## 装册后的复读

    ![Fixture image](images/fixture.png "Local fixture")

    复读从第一幅图开始，到最后一段结束。编辑确认每一处替代文字都是 Fixture image，资源路径都是 images/fixture.png。图片加载失败时，替代文字仍能说明这个位置原本有图；加载成功时，周围文字不应被挤进不可读的缝隙。

    [local-picture]: images/fixture.png "Local fixture"
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    入口视角 | 摄影记录从门口向内展开，画面边缘与展板边缘并不完全重合。文字先说明拍摄位置，再解释画面没有覆盖的区域。这样读者不会把一张局部照片当成完整平面图，也不会用照片里的距离直接替代现场测量。
    墙面标识 | 墙面标识与照片中的小字存在不同阅读距离，编辑分别记录现场可读性和图像可辨认性。缩略图无法展示的内容用普通文字补足。档案保留本地图像路径，换一台设备查看时仍能找到同一张视觉参照。
    展板接缝 | 展板接缝在侧光下明显，在正面照片中却容易消失。摄影说明写清光线方向，并记录另一角度的观察。正文解释这种差异，避免读者误认为展板在两次拍摄之间发生移动，或把阴影当成实际裂缝。
    拍摄高度 | 相机高度影响展板边缘的透视关系，图片册因此记录镜头大致位置。显示尺寸只决定页面里的占用范围，不能反推出现场物体大小。编辑将测量数据写进文字，让图像承担它确实能够提供的参照作用。
    局部裁切 | 局部照片突出细节，同时也丢失周围关系。说明先交代细节位于哪块展板，再说明裁切边界之外还有什么。重复使用夹具保持图像内容稳定，使本篇观察重点落在不同 Markdown 写法与段落之间的连接。
    替代文字 | 替代文字在本套夹具里固定为英文名称，编辑不以它替代正式图注。普通段落负责说明展陈记录的目的，图像负责提供一致资源。读者通过二者的邻接关系理解材料，而不用依赖某种额外图片插件。
    链接入口 | 图片作为链接入口时仍保留相同资源路径，目标地址则指向文字档案。编辑检查二者各自含义，避免把链接地址误写成图片源。正常正文在图像之后继续，保证点击结构不会意外覆盖后面整段说明。
    离线装册 | 装册时按相对目录保存图像与正文，文件夹移动后仍能建立相同关系。检查从资源路径开始，再核对替代文字和显示尺寸。整个过程无需外部图床，因此图像服务的响应速度不会改变长文基准的内容。
  ROWS
}

wide_table = [
  '| 样本 | 清晨读数 | 午后读数 | 夜间读数 | 采集窗口 | 仪器编号 | 位置说明 | 异常描述 | 复核人员 | 状态 |',
  '| :--- | ---: | ---: | ---: | :---: | :--- | :--- | :--- | :--- | :--- |'
]
12.times do |i|
  wide_table << "| W#{format('%02d', i + 1)} | #{18 + i}.2 | #{23 + i}.8 | #{16 + i}.5 | 06:30–21:40 | SENSOR-WIDE-#{1000 + i} | 西侧平台第#{i + 1}处连续观察位置 | 标签含 a\\|b 与 `raw_value`，需要完整保留 | 记录员#{i + 1} | #{i.even? ? '**已复核**' : '*待重读*'} |"
end
CASES << {
  id: '12-wide-table', title: '屋顶气象台的横向记录',
  features: %w[wide-table table-alignment escaped-pipe inline-code-in-table long-cells], layout: :numbered,
  sections: [<<~'MD' + "\n" + wide_table.join("\n") + "\n", <<~'MD'],
    # 屋顶气象台的横向记录

    屋顶气象台把一天的观察整理成横向比较表。每行代表一个位置，每列代表一种含义，不能为了适应窄屏而省略关键字段。这份记录有十列，既包含数字，也包含长中文说明与不可随意拆开的仪器编号，用来观察宽表格和正文之间的布局关系。

    ## 横向比较的前提

    清晨、午后与夜间读数来自不同时间窗口，因此它们的差异不能直接归因于位置。记录员保留采集窗口与仪器编号，复核时按完整行读取。对齐分别采用左对齐、右对齐与居中，数值列和叙述列仍有各自清晰的边界。

    ### 本次记录表
  MD
    ## 从表格回到屋顶

    表格之后的段落不继续承担列结构。记录员把需要重看的位置带回现场，先核对标签，再比较测量环境。某一列较长并不表示那项信息比其他列更重要，横向排布只是让相同字段容易比较。

    一项异常如果只有简短状态词，下一班很难知道如何处理。正文因此补上现象、条件与复核计划，让表格保持可扫描，同时让解释有足够空间。最后的总结只针对本次记录，不从十二个样本推断整个城区的温度。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    仪器对应 | 每个仪器编号与位置标签同时核对，避免表格里的完整数字对应了错误地点。工作人员先读位置，再读编号，最后记录读数。表格提供比较便利，现场核对则保证这些比较确实建立在正确对象之上。
    时间窗口 | 清晨窗口内也可能有不同采集时刻，因此记录员保留具体开始与结束时间。比较结果时先检查时间差，再讨论环境因素。横向表格里的居中列帮助识别窗口，但不会自动消除时间不一致带来的解释限制。
    长位置名 | 屋顶位置名称包含方向、设施和序号，省略后容易与相邻点混淆。表格保留完整名称，正文提供找到该点的路线。窄屏显示时可以出现横向空间需求，信息本身不能因此被截成没有意义的前几个字。
    原始字段 | 原始字段使用 `raw_value` 表示尚未汇总的数据，显示文字与实际数值分开核对。编辑检查代码样式是否在单元格内结束，再继续读取下一列。字段名称不参与温度计算，却帮助复核者找回来源文件。
    竖线样本 | 标签里出现的 a\|b 是一个完整内容，不应被误拆成两列。转义竖线与表格结构竖线相邻时更容易暴露解析问题。记录员保留源写法，并核对每行实际字段数，让视觉上的整齐与逻辑结构保持一致。
    状态标记 | 已复核与待重读对应不同工作状态，样式只是辅助扫描。正文说明待重读的原因，避免读者把它理解成设备一定故障。每次状态变化记录时间与经办人，使横向比较表也能追踪自身的修订过程。
    数值对齐 | 数字列采用右对齐以便比较位数，但小数位的格式仍由来源决定。编辑不为了视觉一致增加未经确认的精度。读者应当能够从完整行理解数值条件，而不是只比较一列里看起来更大的数字。
    表后交接 | 交接说明位于表格之后，重新进入正常段落宽度。记录员逐项列出下一班需要确认的位置，并回指对应样本号。读者可以先扫描表再阅读解释，也可以从某个问题段落返回完整行核对上下文。
  ROWS
}

long_rows = [
  '| 批次 | 抽屉 | 数量 | 复核结果 |',
  '| :--- | :--- | ---: | :--- |'
]
88.times do |i|
  long_rows << "| L#{format('%03d', i + 1)} | #{('A'.ord + i / 22).chr}-#{format('%02d', i % 22 + 1)} | #{3 + i % 9} | #{['封签完整，数量与登记一致', '纸签略有褪色，已另作记录', '位置已复读，等待第二人签收', '保留原标签并补上批次索引'][i % 4]} |"
end
CASES << {
  id: '13-long-table', title: '资料柜的逐格盘点',
  features: %w[long-table many-rows table-before-after paragraphs numeric-alignment], layout: :prose,
  sections: [<<~'MD' + "\n" + long_rows.join("\n") + "\n", <<~'MD'],
    # 资料柜的逐格盘点

    资料柜有四组抽屉，盘点表按实际打开顺序记录八十八行。表格很长，却不需要很多列：批次、位置、数量与复核结果已经能够支持本次交接。长表的目的在于保留顺序，让读者检查中段和末段时仍能知道自己正在读哪一批材料。

    ## 开柜前

    两位工作人员分别持有旧目录和空白记录表。第一位读出标签，第二位核对实物；出现差异时先暂停计数，再回到来源确认。数量列只记录本次盘点结果，不悄悄覆盖历史目录，也不因为多数行一致就跳过后面的抽屉。

    ## 八十八行连续记录
  MD
    ## 合柜后

    最后一行结束后回到普通段落，交接者把未签收的项目单独记入下一班任务。表格越长，越需要明确说明最后一次核对停在哪里。末段不依赖滚动位置表达完成，而是用批次号写出工作范围。

    本次盘点保留旧纸签，即使另加新标签也不丢弃原件。未来若发现编号对应有误，可以从原始标签重新追溯。长表记录的是一次有边界的工作，不是保证档案永远不会变化的声明。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    抽屉顺序 | 抽屉按照柜面顺序打开，跨组时重新读出组号，防止眼睛沿长表滑动而跳过一行。记录员在纸本上保留暂时停顿的位置，恢复工作时先复读上一行，再开始下一项。这样能减少长时间重复操作造成的错位。
    封签状态 | 封签完整表示本次检查没有发现破损，不表示里面每份材料都经过重新鉴定。盘点表采用明确而有限的措辞，正文补充检查范围。接班者可以据此决定是否需要开封复核，而不会误读成所有内容都已确认。
    数量差异 | 数量与旧目录不一致时，先确认计数单位是否相同。有的记录按袋，有的按页，数字不能直接比较。工作人员把单位说明写入对应批次，保留旧数值来源，待依据充分后再更新正式目录中的结果。
    纸签褪色 | 褪色纸签在侧光下仍能辨认，工作人员先记录原文再制作补充标签。新标签注明来源，旧标签继续留在原位。这样盘点表能够帮助寻找材料，也能说明新增信息依据什么形成，避免后来只剩一个没有来历的编号。
    中段停顿 | 工作在中段暂停时，记录最后完成的批次与下一项待办。返回后由两人共同核对连续位置，再继续往下盘点。长表显示可以跨过很多屏幕，但实际工作顺序不能依靠屏幕停留处或记忆中的大概位置维持。
    第二人签收 | 第二人签收表明对应项目已经复读，不用勾选外观代替责任记录。若签收人更换，新的经办者先了解前面的异常项。正文解释交接方式，表格只保留可扫描结果，使长篇材料既便于浏览也便于追查。
    标签索引 | 批次索引把抽屉位置与资料目录关联起来，两者并不是同一种编号。工作人员核对时分别读出，避免看见相似数字便认定一致。位置改变后保留迁移记录，让过去的表格仍能解释材料曾经存放在哪里。
    末行复核 | 末行复核要确认本次范围已经走完，而不是只检查最后一项的数量。工作人员从开柜记录核对总批次，再处理未签收项。最后一段写明工作条件与剩余问题，使长表的结束有可理解的业务含义。
  ROWS
}

CASES << {
  id: '14-c', title: 'C 缓冲区巡检教程',
  features: %w[code-c fenced-code indented-code code-comments mixed-tutorial lists], layout: :numbered,
  sections: [<<~'MD', <<~'MD'],
    # C 缓冲区巡检教程

    本篇从一段固定容量的读取缓冲区出发，解释边界、终止符和返回状态之间的关系。示例只处理内存中的字节，不连接设备，也不读取用户文件。教程让解释段落和代码交替出现，避免一整篇只有代码或只有概念。

    ## 一、把容量写进接口

    ```c
    #include <stddef.h>
    #include <stdio.h>

    typedef struct {
        unsigned char bytes[64];
        size_t used;
    } SampleBuffer;

    static int append_byte(SampleBuffer *buffer, unsigned char value) {
        if (buffer == NULL || buffer->used >= sizeof buffer->bytes) {
            return 0;
        }
        buffer->bytes[buffer->used++] = value;
        return 1;
    }

    static unsigned checksum(const SampleBuffer *buffer) {
        unsigned sum = 0;
        for (size_t i = 0; i < buffer->used; ++i) {
            sum = (sum + buffer->bytes[i]) & 255u;
        }
        return sum;
    }

    int main(void) {
        SampleBuffer buffer = {{0}, 0};
        const unsigned char source[] = {17, 23, 42, 8};
        for (size_t i = 0; i < sizeof source; ++i) {
            if (!append_byte(&buffer, source[i])) return 1;
        }
        printf("used=%zu checksum=%u\n", buffer.used, checksum(&buffer));
        return 0;
    }
    ```

    返回值表示这次追加是否成功。调用者只有在成功之后才能认为 `used` 已经增加，容量判断也必须发生在写入之前。说明中的尖括号与代码中的头文件名称处在不同语境，渲染时都要完整保留。

    ## 二、区分文本与字节

    字节缓冲区不承诺末尾存在零字节，因此不能把它随意交给字符串函数。若要打印文本，应当另设容量规则并写入终止符。这里先保留最小接口，让每个分支的含义都容易检查。

        unsigned char example[] = {0, 1, 255};
        size_t example_size = sizeof example;

    上方缩进代码没有语言标签，与围栏代码形成对照。下一段恢复正常文本宽度，继续解释零字节也是有效数据，不表示所有读取过程都已经结束。
  MD
    ## 三、复读调用者

    1. 先初始化结构体。
    2. 再逐个追加字节。
    3. 每次检查返回状态。
    4. 最后只遍历已经使用的区域。

    教程没有用复杂抽象隐藏边界条件。读者可以从结构体定义开始，沿每一次读写走完示例。测试空缓冲区、容量恰好用尽和再次追加三种情形，便能理解这个接口承诺了什么，以及哪些行为仍由调用者负责。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    初始化状态 | 初始化同时设置存储内容和使用长度，其中使用长度决定后续遍历范围。即使内存里已有旧字节，只要接口遵守长度字段，也不应把未使用区域当成有效输入。教程先解释这个约定，再展示任何访问表达式。
    容量判断 | 写入前比较当前长度和数组容量，能够把失败路径留在修改之前。调用者看到失败返回时，缓冲区状态应与调用前一致。记录这条约定有助于复查代码，不必依靠阅读者猜测某个错误分支是否已经写入了一半。
    无符号数据 | 字节使用无符号类型可以让取值范围直接对应原始输入。若参与更宽的算术运算，仍要理解整型提升和结果范围。示例校验和明确限制到八位，正文解释这一选择只是演示规则，不替代具体协议要求。
    有效长度 | 有效长度表示已经成功存入的字节数，遍历条件因此采用严格小于。数组容量表示可容纳总量，不能拿它替代本次数据长度。教程把这两个概念放在相邻段落，让读者检查同一个循环时能同时看到两项约束。
    失败分支 | 失败分支在写入之前返回，调用者可以选择停止或报告输入过长。示例选择停止以突出状态检查，实际系统可依据业务决定后续处理。重要的是让失败语义写在接口说明里，不把错误悄悄转成看似成功的短数据。
    输出格式 | 输出长度使用对应的格式说明，校验和则按无符号结果展示。正文说明类型和格式之间的关系，避免只复制一行打印语句。输出本身不是对算法正确性的完整证明，还需要根据边界输入检查状态变化。
    空输入项 | 空输入不执行追加循环，使用长度保持为零，校验和也从明确初值开始。这个路径没有特殊技巧，却常常暴露未初始化状态。教程让读者先手工走完一次空路径，再比较普通输入，理解两者共用的接口约定。
    审阅顺序 | 审阅从存储定义走到写入分支，再走到调用者和输出。这样每个访问都能找到对应边界，而不是只看最终打印结果。记录疑问时指出具体条件和状态变化，让下一位读者可以用相同输入重复检查。
  ROWS
}

CASES << {
  id: '15-cpp', title: 'C++ 书架目录的值与视图',
  features: %w[code-cpp templates angle-brackets code-strings fenced-code mixed-tutorial], layout: :headings,
  sections: [<<~'MD', <<~'MD'],
    # C++ 书架目录的值与视图

    目录程序保存书名与架位，并给出按编号查找的简单接口。本篇关注对象寿命和返回值的含义，不把容器名称本身当成正确性的保证。解释文字与含模板尖括号的 C++ 代码交替出现，读者可以从每段说明回到对应声明。

    ## 一、让目录拥有字符串

    ```cpp
    #include <algorithm>
    #include <iostream>
    #include <optional>
    #include <string>
    #include <vector>

    struct Entry {
        int id;
        std::string title;
        std::string shelf;
    };

    class Catalogue {
    public:
        explicit Catalogue(std::vector<Entry> entries)
            : entries_(std::move(entries)) {}

        std::optional<Entry> find(int id) const {
            const auto it = std::find_if(entries_.begin(), entries_.end(),
                [id](const Entry& entry) { return entry.id == id; });
            if (it == entries_.end()) return std::nullopt;
            return *it;
        }

    private:
        std::vector<Entry> entries_;
    };

    int main() {
        Catalogue catalogue({{17, "Paper routes", "A-03"},
                             {24, "Window notes", "B-11"}});
        if (const auto found = catalogue.find(17)) {
            std::cout << found->title << " @ " << found->shelf << '\n';
        }
    }
    ```

    `std::optional<Entry>` 明确表达可能找不到结果。示例返回一个值，让调用者拿到独立副本，避免把内部元素引用的有效期留成隐含条件。这个选择有复制成本，但对小型教学目录容易解释，也便于讨论接口承诺。

    ## 二、缺少结果时发生什么

    - 找到编号，返回完整条目。
    - 没有找到，返回空结果。
    - 调用者先检查状态，再访问成员。

    尖括号出现在模板参数里，双冒号出现在限定名称里，箭头出现在成员访问里。它们都是代码内容，不应被解释成 HTML 或引用标记。
  MD
    ## 三、对照实际需求

    如果目录规模很大，复制成本可能值得另行讨论；如果目录会修改，视图寿命更需要明确。先写清使用场景，再选择返回值、引用或其他所有权方式，能让性能讨论与正确性讨论落在同一个接口上。

    最后复读构造、查找和调用三处代码，确认每个字符串由谁拥有、查找失败如何表达、调用者何时可以读取结果。教程到这里结束，读者仍可以沿着具体对象的寿命检查每一步。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    条目所有权 | 条目中的字符串由目录条目自己保存，不依赖传入字符数组继续存在。说明所有权能帮助调用者判断哪些临时对象可以安全使用。教程把这层关系写进正文，避免只凭类型名称推测数据从哪里来、会活多久。
    构造边界 | 构造函数接收条目集合并建立内部状态，之后的查找以这份状态为准。调用者原先的集合怎样变化，不应影响已完成构造的目录。复核代码时沿参数进入成员的路径检查，而不是只看构造后的输出是否正确。
    可选结果 | 可选结果把没有找到变成正常可表达的状态，调用者需要显式判断。目录不为缺失条目随意制造空标题或零编号，因为这些值也可能有业务含义。正文解释缺失路径，帮助读者理解查找失败并非程序必然崩溃。
    条件捕获 | 查找条件只捕获需要的编号，比较发生在每个条目的编号字段上。明确捕获内容有助于审阅依赖，避免条件意外使用其他可变状态。教程保持表达式简短，让读者能把条件与接口参数直接对应起来。
    返回副本 | 返回副本使调用者不必依赖目录内部存储位置，代价是复制条目内容。这个取舍应根据使用规模评估，不能只凭某种写法更短决定。示例先选择容易说明的语义，再把性能问题留作有依据的扩展讨论。
    常量接口 | 查找接口声明为常量成员，表达这次查询不会修改目录的可见状态。它帮助阅读者理解操作目的，但仍需检查实现是否遵守其他生命周期条件。正文把语义和具体路径结合，避免把一个关键字当成所有正确性的证明。
    缺失编号 | 查询不存在的编号时，应走到明确的空结果分支。读者可以手工选择一个新编号，沿条件比较直到末尾，检查调用者没有继续访问成员。这种具体走查比只重复成功示例更能暴露接口说明中的遗漏。
    接口复读 | 复读先问调用者需要什么，再问目录能够承诺什么，最后才讨论实现容器。把问题按这个顺序写出来，可以减少不必要的复杂度。示例结束时仍保留简短代码，让每项承诺都能找到对应实现位置。
  ROWS
}

long_event_line = 'const archivedEvents = ' + JSON.generate(36.times.map { |i| { sequence: i + 1, topic: "window-resize-observation-#{format('%03d', i + 1)}", state: 'queued', source: 'local-caption-desk' } }) + ';'
CASES << {
  id: '16-javascript', title: 'JavaScript 事件流水的批次处理',
  features: %w[code-javascript long-single-line-code json-like-objects fenced-code mixed-tutorial], layout: :prose,
  sections: [<<~'MD' + "\n```javascript\n" + long_event_line + "\n```\n", <<~'MD'],
    # JavaScript 事件流水的批次处理

    页面事件经常成串到达，记录程序需要区分收到的顺序和处理完成的顺序。本篇使用内存数组演示一次批次归档，不访问网络、不依赖计时器精度。段落先交代数据约定，再给出短代码，最后保留一条很长的单行样本。

    ## 一、把待办移出共享数组

    ```javascript
    const pending = [];
    let nextSequence = 1;

    function record(topic, payload) {
      pending.push({ sequence: nextSequence++, topic, payload });
    }

    function takeBatch(limit) {
      if (!Number.isInteger(limit) || limit < 1) {
        throw new RangeError("limit must be a positive integer");
      }
      return pending.splice(0, limit);
    }

    record("opened", { room: "north" });
    record("resized", { width: 360, height: 640 });
    const batch = takeBatch(8);
    const labels = batch.map(({ sequence, topic }) => `${sequence}: ${topic}`);
    console.log(labels.join("\n"));
    ```

    取出批次之后，后续新增事件仍进入待办数组。示例不在遍历过程中继续修改同一批次，从而让本轮边界容易解释。模板字符串中的反引号属于围栏内部，不会结束外面的代码块。

    ## 二、长单行归档样本

    下一段代码只有一条很长的源行，故意不手工拆分。它用于观察超过视口宽度的代码怎样占用空间；后面的普通段落应恢复正文宽度。数据是原创本地样本，不携带远程地址或外部状态。
  MD
    ## 三、明确处理结果

    批次被取出只说明它离开待办队列，不自动说明每个事件都已处理成功。真实接口需要记录成功、失败与重试策略。教程将这两种状态分开解释，避免用一个数组长度概括全部工作。

    - 输入序号用于理解到达顺序。
    - 批次边界用于确定本轮范围。
    - 处理记录用于说明每项实际结果。

    收尾再读一次短代码与长单行：它们的视觉长度不同，但都必须完整保留括号、字符串和末尾分号。正文不会为了方便截图而删掉后半段数据。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    到达序号 | 到达序号在记录入口分配，帮助复原事件进入系统的先后。它不表示事件已经处理，也不替代业务时间字段。教程把这些含义分别写清楚，使读者看到一个递增数字时不会推断出接口没有承诺的处理顺序。
    批次上限 | 批次上限先检查是否为正整数，再用于截取数组。失败输入在修改数组前被拒绝，便于调用者理解状态是否改变。正文用具体条件解释这一点，避免只告诉读者传一个合理的数而不说明合理的边界。
    对象内容 | 每个事件对象包含主题与负载，二者承担不同职责。主题方便分派，负载提供该事件的具体数据。记录程序不根据主题长度估计处理成本，教程也不把对象显示为一行就当成它一定足够简单。
    队列边界 | 取出的数组表示本轮固定范围，新事件继续进入待办区域。这样本轮遍历有清楚结束条件，不会因为不断追加而无意延长。说明文字强调这是一次同步演示，异步消费者仍需根据实际接口约定处理状态。
    模板字符串 | 模板字符串把序号与主题组合成可读标签，插值表达式仍在代码范围内。渲染时需要保留反引号和大括号，不能把它们当成外部 Markdown 结构。正文随后恢复普通排版，说明输出标签并不是原始数据。
    长行内容 | 长单行包含很多同结构但不同编号的对象，目的在于保留真实宽度压力。代码不能因为超出可见区域就被截断保存，水平查看与文本完整性是两个问题。读者应能在源文件中找到最后一个对象和结束分号。
    失败记录 | 单项处理失败后，程序需要知道是否允许重试，以及重试是否会造成重复效果。示例没有假装批次取出就等于工作完成，而是在说明里明确下一层责任。接口设计从这些可观察结果开始，再决定如何组织异步代码。
    回读输出 | 回读输出时先比较事件总数与序号范围，再抽查主题和负载是否对应。只看第一行输出容易漏掉长批次末尾的问题。教程让收尾段回到完整数据，提醒读者用边界与状态判断结果，而不是只凭页面是否显示了代码。
  ROWS
}

CASES << {
  id: '17-typescript', title: 'TypeScript 借阅状态的显式转换',
  features: %w[code-typescript discriminated-unions generics fenced-code task-lists mixed-tutorial], layout: :tasks,
  sections: [<<~'MD', <<~'MD'],
    # TypeScript 借阅状态的显式转换

    借阅记录有可用、借出和维修三种状态，操作不能对所有状态一视同仁。本篇用带区分字段的联合类型表达差异，再把运行时条件写进转换函数。类型帮助描述程序，却不会自动验证来自外部的数据，所以正文同时解释接口边界。

    ## 一、先列出状态

    ```typescript
    type Available = { kind: "available"; itemId: string };
    type Borrowed = { kind: "borrowed"; itemId: string; readerId: string };
    type Repairing = { kind: "repairing"; itemId: string; ticket: string };
    type ItemState = Available | Borrowed | Repairing;

    type Result<T> =
      | { ok: true; value: T }
      | { ok: false; message: string };

    function borrow(state: ItemState, readerId: string): Result<Borrowed> {
      if (state.kind !== "available") {
        return { ok: false, message: "item is not available" };
      }
      if (readerId.trim() === "") {
        return { ok: false, message: "reader is required" };
      }
      return {
        ok: true,
        value: { kind: "borrowed", itemId: state.itemId, readerId }
      };
    }

    const initial: Available = { kind: "available", itemId: "book-017" };
    const result = borrow(initial, "reader-042");
    if (result.ok) {
      console.log(result.value.readerId);
    } else {
      console.log(result.message);
    }
    ```

    `kind` 说明当前状态，`ok` 说明一次操作结果。这两个字段回答不同问题。借出状态不能再次借出，空读者编号也不能进入成功结果；失败分支保留明确消息，让调用者有可处理的信息。

    ## 二、检查转换路径

    - [x] 可用状态与有效读者编号产生借出状态。
    - [ ] 借出状态尝试再次借出时得到失败结果。
    - [ ] 维修状态保持原样并报告失败。
    - [x] 空编号在创建新状态之前被拒绝。

    任务方框在这里记录读者练习进度，不参与类型系统。正文继续解释这份示例只处理内存值，来自表单或文件的输入仍需独立验证。
  MD
    ## 三、把类型带回接口

    外部输入首先是未知数据，只有检查过字段和取值后，才可以按状态类型处理。使用断言可以让编译器接受表达式，却不能改变实际数据。本篇因此从可验证的条件出发，避免把类型标注当成运行时事实。

    收尾复读联合成员、转换条件和调用者分支。三者共同表达完整约定：有哪些状态、何时允许变化，以及失败之后调用者能看到什么。泛型尖括号与字符串竖线都留在代码围栏中，后续段落恢复普通文本。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    区分字段 | 区分字段采用稳定字符串，让每个分支能够判断当前状态。它不只是为了缩短条件表达式，更在接口层说明哪些字段可以同时存在。教程逐个列出成员，帮助读者从实际数据理解联合，而不是先记住抽象术语。
    成功载荷 | 成功结果携带新的借出状态，调用者检查成功标记后才能访问读者编号。失败结果没有伪造同样的载荷，而是给出明确原因。正文把两种结果并列，避免让一个始终存在但可能为空的对象掩盖操作是否完成。
    原值保持 | 转换函数创建新对象，不在失败路径中修改传入状态。这样调用者可以根据返回结果决定是否替换原记录。教程说明这一约定，使审阅者能够沿每个分支检查状态变化，而不必猜测失败前是否已经修改部分字段。
    编号检查 | 编号检查先去除首尾空白再判断是否为空，这只是本例最低条件。实际编号规则可能更严格，需要根据业务定义。代码展示条件发生的位置，正文则解释条件的有限范围，避免读者把教学判断直接当成完整生产规范。
    维修状态 | 维修状态带有维修单号，但不应携带借阅读者作为当前有效信息。不同字段组合由类型显式表达，减少含糊对象。调用者仍需确认外部来源符合这项约定，不能只把原始数据强制转换后就认为字段关系真实存在。
    调用者分支 | 调用者根据结果标记进入成功或失败分支，每一侧只读取允许存在的字段。代码较短，却完整展示了检查之后再访问的顺序。教程把分支与用户能看到的消息对应起来，让类型讨论始终联系可观察行为。
    泛型结果 | 泛型让不同操作共享结果结构，但不要求所有操作共享同一种成功值。借出操作返回借出状态，其他操作可以返回自己的载荷。抽象在这里减少重复，并保留每个接口的具体含义，而不是把所有结果都装进无法解释的任意对象。
    外部边界 | 来自文件的数据可能缺少字段或使用旧版本名称，类型声明不会自动修复这些问题。入口检查需要明确处理未知状态和无效编号，再交给转换函数。教程最后返回这个边界，让编译时描述与运行时验证各自承担清楚责任。
  ROWS
}

CASES << {
  id: '18-python', title: 'Python 巡检读数的分组报告',
  features: %w[code-python fenced-code indentation dictionaries mixed-tutorial blockquotes], layout: :numbered,
  sections: [<<~'MD', <<~'MD'],
    # Python 巡检读数的分组报告

    巡检记录按到达顺序排列，报告却需要按地点汇总。本篇用内存中的小样本说明分组、空输入和输出顺序之间的关系。代码不读取任何真实文件，示例数据足以让读者手工核对每个结果，再把同样的检查方法应用到更长资料。

    ## 一、收集而后计算

    ```python
    from collections import defaultdict
    from dataclasses import dataclass
    from statistics import mean

    @dataclass(frozen=True)
    class Reading:
        location: str
        value: float

    def summarize(readings):
        groups = defaultdict(list)
        for reading in readings:
            if not reading.location.strip():
                raise ValueError("location is required")
            groups[reading.location].append(reading.value)

        report = []
        for location in sorted(groups):
            values = groups[location]
            report.append({
                "location": location,
                "count": len(values),
                "average": mean(values),
                "minimum": min(values),
                "maximum": max(values),
            })
        return report

    sample = [Reading("north", 18.5), Reading("south", 21.0),
              Reading("north", 19.5), Reading("south", 20.0)]
    for row in summarize(sample):
        print(f"{row['location']}: {row['count']} / {row['average']:.2f}")
    ```

    分组阶段只建立地点与读数的关系，计算阶段再逐组生成结果。排序让输出顺序明确，不依赖输入偶然先出现哪个地点。每个组至少有一个读数，所以均值、最小值与最大值在这里都有对应数据。

    ## 二、理解空输入

    > 空输入返回空报告。
    > 这表示没有可汇总记录，不表示所有地点的平均值都是零。

    数字零可能是真实读数，不能用来替代缺少数据。说明文字把两种情形分开，调用者才知道应该显示空状态还是显示有效数值。
  MD
    ## 三、在扩展前保留约定

    示例假设读数已经是适合计算的有限数值。如果入口允许任意字符串、无穷大或缺失字段，需要先定义清洗与拒绝规则。把这层约定写清楚，比在均值函数外面增加一个无法解释的异常捕获更有帮助。

    最后检查缩进层级：分组循环、地点循环和输出循环承担不同工作。围栏结束后，普通正文不应继续呈现为代码。报告的目的不是制造更多数字，而是让每个数字都能回到原始记录与计算范围。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    地点字段 | 地点字段先检查是否为空，再作为分组键使用。大小写和别名是否合并需要单独规则，本例保持输入原样。教程把这点写进说明，让读者知道字典分组只能忠实区分字符串，不能自动判断两个名称是否指同一位置。
    列表分组 | 每个地点对应一份读数列表，原始数量在计算之前得到保留。这样可以同时计算均值和范围，也容易核对某个组有多少输入。对于更大数据可以讨论其他策略，但应先理解当前实现保存了哪些信息和需要多少空间。
    均值含义 | 均值描述本次样本的中心，不说明一天所有时段的完整情况。报告保留数量和极值，让读者知道均值来自怎样的范围。教程用两条读数演示计算，再提醒实际采样时间也可能影响地点之间的比较。
    空报告 | 空报告没有伪造地点，也没有制造零值行，调用者可以据此显示没有记录。这个约定让正常空输入与计算错误保持可区分。正文用完整句子解释返回内容，避免阅读者看到空列表就误以为程序一定失败。
    输出排序 | 输出按地点字符串排序，使相同输入集合在不同到达顺序下仍有稳定展示。排序并不改变每组读数含义，只改变报告行的排列。教程明确这个层次，帮助读者把展示需求与统计计算分开复核。
    浮点展示 | 输出保留两位小数只是展示选择，不会提高原始测量精度。报告内部仍保留计算结果，调用者应根据数据来源决定如何展示。正文强调显示格式与数据质量的区别，防止整齐的小数位给人不恰当的确定感。
    不变记录 | 冻结的数据记录减少示例中意外修改字段的可能，但列表和分组仍是另外的对象。教程沿对象实际使用方式说明责任，不把一个装饰器当成整个程序不可变的证明。审阅时仍需检查每个容器如何被创建和传递。
    边界复查 | 复查选择空输入、单地点单读数和多个地点交错输入三种情形。每种情形都能手工写出预期结果，帮助确认数量与顺序。教程结束后读者仍有明确检查路径，而不是只有一段看起来能够运行的代码。
  ROWS
}

CASES << {
  id: '19-json', title: '离线展览配置的逐层阅读',
  features: %w[code-json nested-objects arrays unicode-strings json-escapes fenced-code mixed-tutorial], layout: :bullets,
  sections: [<<~'MD', <<~'MD'],
    # 离线展览配置的逐层阅读

    展览终端从本地配置得到标题、顺序与资源路径。配置不是说明书的替代品：字段需要有明确含义，默认值需要有具体规则，版本变化也需要可追踪。本篇把一份完整 JSON 放在长文中，解释对象与数组如何表达不同关系。

    ## 一、顶层是一个对象

    ```json
    {
      "schemaVersion": 1,
      "exhibition": {
        "id": "paper-window",
        "title": "纸窗 / Paper window",
        "offline": true,
        "revision": 7,
        "subtitle": null
      },
      "layout": {
        "width": 360,
        "fontSize": 16,
        "caption": "A quoted label: \"north wall\"",
        "lineBreakSample": "first line\nsecond line",
        "unicodeSample": "caf\u00e9"
      },
      "panels": [
        {
          "id": "entrance",
          "order": 1,
          "title": "从入口开始",
          "image": "images/fixture.png",
          "alt": "Fixture image",
          "tags": ["local", "introductory"]
        },
        {
          "id": "workbench",
          "order": 2,
          "title": "工作台的细节",
          "image": "images/fixture.png",
          "alt": "Fixture image",
          "tags": []
        }
      ],
      "credits": {"editor": "Lin", "reviewer": "Ada"}
    }
    ```

    顶层对象组织不同类别的字段，展板数组保留顺序。字符串中的转义引号属于字段内容，换行转义表示一个字符串内部的换行信息。JSON 代码不使用注释、不保留尾逗号，使本篇示例可以被标准解析器独立读取。

    ## 二、空值与空集合

    `null` 表示当前约定中的无副标题，空数组表示展板没有标签。二者不能因为画面上都没有额外内容就相互替换。字段缺失又是另一种情况，需要由读取程序决定接受、默认还是报告问题。
  MD
    ## 三、保存版本边界

    配置版本说明字段规则，修订号说明内容更新，两者回答不同问题。读者检查配置时先确认版本，再核对资源路径与展板顺序。本地图片路径沿用 images/fixture.png，配置只引用资源，不在示例中生成资源文件。

    结束前重新读出大括号、方括号、引号与冒号之间的关系。排版必须完整保留这些字符，语法正确性仍需要实际解析确认。教程不把语法可解析误认为全部字段都符合业务要求，后者需要另外的约定与检查。
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    顶层版本 | 版本字段说明读取程序应采用哪组结构约定，不与内容修订次数混用。缺少版本时需要明确处理方式，而不能随意猜测最接近的结构。教程先解释这个入口，再逐层走入对象，帮助读者理解字段不是孤立存在。
    字符串转义 | 字符串里的引号需要转义，否则会提前结束字段内容。代码围栏完整展示反斜杠，正文再解释显示结果与源写法的关系。解析器处理的是源文本，不应从截图里看起来相似的引号推断文件已经有效。
    数组顺序 | 展板数组表达展示顺序，单个对象字段的视觉排列则不应被当成同样的顺序规则。教程把这两种结构并列解释，让读者知道何时可以重排字段、何时必须保留元素位置。内容迁移前先明确这些含义。
    空值约定 | 空值必须由读取方和编写方共享同一解释，不能只因为界面暂时不显示就把字段删除。副标题无值与副标题为空字符串可能代表不同情况。正文提醒读者在结构之外记录语义，避免有效 JSON 携带含糊数据。
    本地资源 | 资源路径按配置文件使用环境解释，本例明确采用固定相对路径。编辑检查文件名、大小写和替代文字，而不把远程地址混入离线配置。图像本身由夹具提供，这份教程只讨论配置如何稳定引用它。
    数字字段 | 宽度和字号在配置中是数值，不是包含单位的字符串。读取程序仍需检查范围与允许值，语法解析不会自动保证数值适合布局。教程以具体字段说明这种差异，让读者避免把解析成功当成所有检查完成。
    内容修订 | 内容修订保留编辑过程，可以在结构版本不变时递增。修订说明记录哪块展板改变，而不是只写一个新数字。这样下一位维护者能够理解内容差异，也能判断缓存或导出结果是否需要重新生成。
    保存回读 | 保存后重新解析并比较关键字段，确认转义、中文标题和数组顺序没有改变。复核从源文本开始，再看终端展示。两种检查互相补充，既防止字符丢失，也避免结构完整但资源目标写错的情况。
  ROWS
}

CASES << {
  id: '20-finish-fallback', title: '从草稿到收尾的混合教程',
  features: %w[mixed-tutorial headings nested-lists task-lists blockquotes inline-html entities links images tables code-json finish-fallback unclosed-emphasis unclosed-code-span unclosed-link unclosed-image incomplete-entity trailing-backslash], layout: :headings,
  sections: [<<~'MD', <<~'MD'],
    # 从草稿到收尾的混合教程

    写作工具接收一份尚未完成的工作笔记，用户可能随时停止输入。本篇先呈现正常的教程结构，再在文件末尾保留未闭合标记。完成输入时，这些片段需要按照参考引擎的规则得到稳定结果，不能让正文长期留在等待更多字符的状态。

    ## 一、建立可复查的记录

    记录至少包含对象、条件和结果。**对象**让读者知道在说什么，*条件*限制结论适用范围，`result` 则应当能回到实际观察。水样 H<sub>2</sub>O 与面积 4 m<sup>2</sup> 放在同一解释句，<u>需要重看的字段</u>随后用普通文字说明理由。

    1. 先确认来源。
       - [x] 保存原始编号。
       - [ ] 补齐观察时间。
         - 与交接表再次核对。
    2. 再整理段落。
       - 将直接观察与推测分别写清。
       - 保留不能确认的范围。

    > 草稿的价值在于保留问题如何形成。
    > 最终显示的稳定性同样重要，因为停止输入本身也是正常工作流。

    ## 二、加入图表与数据

    ![Fixture image](images/fixture.png)

    | 步骤 | 输入 | 输出 |
    | :--- | :--- | :--- |
    | 核对 | 原始编号 | 可追踪条目 |
    | 整理 | 多段草稿 | 连续说明 |
    | 结束 | 不完整片段 | 稳定回退结果 |

    ```json
    {"mode":"draft","width":360,"fontSize":16,"complete":false}
    ```

    链接 [工作记录][work-record] 在文末定义。实体 &amp; 和转义 \*星号\* 作为普通说明出现，正常语法与稍后未完成片段因此能在同一篇文章中对照。
  MD
    ## 三、先结束叙述，再保留未完成输入

    下面的尾部是有意保留的工作草稿，不是生成器漏写内容。前面的正文、图片、表格和代码都已闭合，末尾的未完成片段分别涉及强调、行内代码、图片、实体和链接。每一项都位于普通段落位置，让参考引擎决定最终可见的字面回退。

    结束哨兵位于尾部片段之前的独立段落，因此可以确认最后一段完整叙述已经出现。实际 EOF 紧随未完成链接，文件不增加补全标记，也不通过额外 HTML 包装改变解析规则。

    [work-record]: https://example.org/work/record "Draft record"
  MD
  unfinished: <<~'MD'.chomp,

    *尚未闭合的强调，作者停在这里

    `尚未闭合的行内代码，继续保留原句

    ![Fixture image](images/fixture.png

    尚未完成的实体 &am

    这一段停在一个反斜杠\

    [尚未完成的链接](https://example.org/draft
  MD
  notes: <<~'ROWS'.lines.map { |line| line.strip.split(' | ', 2) },
    原始来源 | 来源先写成可追踪编号，再补上简短说明。草稿即使暂时缺少漂亮标题，也应保留找到原件的方法。教程把完整结构和未完成结构放在一篇里，便于检查停止输入之后已完成内容是否仍然按原样呈现。
    段落边界 | 段落边界帮助区分不同问题，也限制行内语法影响范围。作者可以在一个段落末尾停止，不应因为后面没有新字符就失去此前全部文字。记录员比较源文本与最终显示，关注实际可见内容，而不只看界面是否停止动画。
    样式回读 | 样式回读检查强调开始和结束的位置，确认后续普通文字没有意外继承。对于没有闭合的片段，最终处理采用参考引擎规则。教程不手工补上作者没有输入的符号，因为那样会改变需要验证的原始条件。
    图片路径 | 完整图片采用本地相对路径，末尾还有一项未完成图片输入作为对照。两者使用相同替代文字，但语法状态不同。复核分别检查已完成图片是否正常引用，以及未完成输入是否保留参考引擎应有的可见信息。
    表格收尾 | 表格已经在正常正文区结束，后续解释回到段落。末尾未闭合标记不应让前面表格行消失或重新组合。教程保留短表格而不使用额外扩展，让最终结果容易与标准参考配置进行逐项比较。
    引用范围 | 引用段落明确标出转述内容，后面普通文字继续解释操作条件。停止输入时首先应保留这个已经完成的范围，再处理最后尚未闭合的部分。复核既看尾部，也看中段，避免只关注最后一个片段而漏掉前文变化。
    实体片段 | 完整实体展示正常解码，末尾未完成实体则保留缺少分号的源条件。读者可以比较两者最终显示，确认处理过程没有反复吞掉字符。说明文字围绕同一个工作场景展开，使边界案例仍然是一篇可读教程。
    完成时刻 | 完成时刻表示本次输入不会再有新字符，不表示原文所有语法都已完整。工具需要在这个时刻稳定显示当前内容。教程用真正的文件尾部保留未完成链接，让测试能够区分追加过程中的临时状态与结束之后的最终结果。
  ROWS
}

def render_note(entry, index, layout)
  label, body = entry
  number = index + 1
  case layout
  when :headings then "### 观察 #{number}：#{label}\n\n#{body}\n\n"
  when :bullets then "- **#{number}. #{label}**\n\n  #{body}\n\n"
  when :quotes then "> 记录 #{number}：#{label}\n>\n> #{body}\n\n"
  when :tasks then "- [#{index.even? ? 'x' : ' '}] #{number}. #{label}\n  - 核对依据\n    - #{body}\n\n"
  when :numbered then "#{number}. **#{label}**\n\n   #{body}\n\n"
  else "#{label} / #{number}. #{body}\n\n"
  end
end

def build_markdown(spec, ordinal)
  sentinels = %w[START MIDDLE END].map { |position| "#{position}_#{format('%02d', ordinal)}" }
  opening, closing = spec.fetch(:sections)
  prefix = "#{sentinels[0]}\n\n#{opening.strip}\n\n"
  suffix = "#{closing.strip}\n\n#{sentinels[2]}\n"
  # Reuse a topic-specific observation at most three times; never share padding across cases.
  records = []
  maximum = spec.fetch(:notes).length * 3
  target = 9 * 1024 + (ordinal % 4) * 256
  maximum.times do |index|
    records << render_note(spec[:notes][index % spec[:notes].length], index, spec.fetch(:layout))
    break if prefix.bytesize + suffix.bytesize + records.join.bytesize + sentinels[1].bytesize + 4 >= target
  end
  middle = records.length / 2
  markdown = prefix + records[0...middle].join + "#{sentinels[1]}\n\n" + records[middle..-1].join + suffix
  markdown += spec.fetch(:unfinished, '')
  raise "invalid byte size: #{spec[:id]}: #{markdown.bytesize}" unless (8192..16384).cover?(markdown.bytesize)
  raise "invalid UTF-8: #{spec[:id]}" unless markdown.valid_encoding?
  sentinels.each { |s| raise "nonunique sentinel #{s}" unless markdown.lines.count { |line| line.strip == s } == 1 }
  [markdown, sentinels]
end

if $PROGRAM_NAME == __FILE__
  raise "expected exactly 20 cases, got #{CASES.length}" unless CASES.length == 20
  raise 'duplicate case IDs' unless CASES.map { |c| c[:id] }.uniq.length == 20
  destination = File.expand_path('tests/render_corpus', __dir__)
  FileUtils.mkdir_p(destination)
  built = CASES.each_with_index.map do |spec, index|
    markdown, sentinels = build_markdown(spec, index + 1)
    [spec, markdown, sentinels]
  end
  extras = Dir.glob(File.join(destination, '*.md')).map { |path| File.basename(path) } - CASES.map { |c| "#{c[:id]}.md" }
  raise "unexpected Markdown files: #{extras.join(', ')}" unless extras.empty?
  manifest = { schemaVersion: 1, width: 360, fontSize: 16, cases: [] }
  built.each do |spec, markdown, sentinels|
    name = "#{spec[:id]}.md"
    File.binwrite(File.join(destination, name), markdown)
    manifest[:cases] << {
      id: spec[:id], title: spec[:title], markdown: name, html: "#{spec[:id]}.html",
      sha256: Digest::SHA256.hexdigest(markdown), features: spec[:features], sentinels: sentinels
    }
    puts "#{name}: #{markdown.bytesize} bytes"
  end
  File.binwrite(File.join(destination, 'manifest.json'), JSON.pretty_generate(manifest) + "\n")
  puts "20 cases, #{built.sum { |_, text, _| text.bytesize }} Markdown bytes"
end
