#import "@local/sysu-assignment:0.1.0": *

#show: assignment.with(
  title: "第一次作业",
  subtitle: "信息安全技术",
  student: (name: "元朗曦", id: "23336294"),
  lang: "zh",
)

#problem[
  已知文件“5-ciphertext.txt”是使用某种我们所学习过的古典密码加密得到的一段密文，请尝试破译之，恢复其使用的密钥和对应的明文，并记录破译过程的关键步骤．
  
  ```txt
  QVTVJKJMBVWKKUEVVKCVIVJKJMHLOEQECZMDRTNHWBGZRRLFTAEYMEEQESINCAIOITKXWLVDGBWVHD
  WAIUSKDMGLULKZTKXFDMHLGIGBPUHZVUJZXSGIQSIKQNPSPZPBDALVJICKWFHBWLIEGUNDMKJWJAME
  EWCCIEKMCJIKJIIPWRPMCJVPRBXVRJEPTTIJJWJSHSGLTZMXPMSASSGATJYIGMKLRZHICLEMGASYSG
  RMGRRFYAPSPKJMSLXRKTHVJKJMHJLVOMHVPFPOPZXYGIIAETMMGKSVUVDAOEQEIOIBGGQLMEICHLHJ
  VIILHUKZTYIEVTNZITWZXACJJWJSHEQBGLPPQVIOIVPKGFTKKWCZGYGUTIIZPOHLGIGBXUWKGISRII
  ESWVVJRZXUGZRTTKIDCVSZXYCBHLGLTQIFVVNGHVPVNGDUWVEZTJCFHBWLOVAVDDEUCGHRIIESWVVJ
  RZXUGZRTTPWLPLTYWKQWSHWRFDDJEKKVVALRVBWLIEVQGLGIAXIVKICXWPGUGAXNRGTWRLWJDMBHHV
  EWBWPVVMAFTLDTXJMEUBPYOTQVIYEJVBDALVPWIPSEQNHLGLTQIFFPQJHJYIKBNALRVAJNKVUBHRIV
  RQCNECIWGPXYOAHLGIGBXTTIQDTZWVECGPXP
  ```
][
  #strong[结论．]
  该密文使用的是 Vigenère（维吉尼亚）密码，密钥为
  $
    "CIPHER".
  $
  取 $A = 0, B = 1, ..., Z = 25$，逐字符使用
  $
    p_i = c_i - k_(i mod 6) mod 26
  $
  解密，即可恢复明文．

  #strong[破译过程．]

  + 首先去除空白并统一为大写字母，得到长度为 $660$ 的字母串．其总体重合指数（index of coincidence）为
    $
      "IC" = (sum_i f_i(f_i - 1)) / (N(N - 1)) approx 0.0433.
    $
    该值高于均匀随机字母串的约 $1 / 26 approx 0.0385$，但明显低于普通英文的约 $0.066$，符合多表代换密码的特征，因此优先考虑 Vigenère 密码．

  + 分别假设密钥长度为 $1$ 至 $20$，将密文按位置模密钥长度分组，并计算各组重合指数的平均值．当候选长度为 $6$ 时，平均值约为 $0.0681$；当长度为 $12$ 和 $18$ 时也出现峰值，因为它们是 $6$ 的倍数．因此取最短的合理周期 $6$ 作为密钥长度．

  + 将密文按下标模 $6$ 分成六个子序列．每个子序列都相当于一个 Caesar（凯撒）密码．对每一列枚举 $26$ 种位移，并将解密后的字母频率与英文频率作卡方检验；六列的最小卡方值分别出现在位移
    $
      2, 8, 15, 7, 4, 17,
    $
    对应字母
    $
      C, I, P, H, E, R.
    $
    因而候选密钥为 `CIPHER`．

  + 用该密钥解密后，开头得到
    ```text
    ONEOFTHEMOSTIMPORTANTOFTHESEKNOWNSIMPLYAS...
    ```
    其字母分布、英文单词和上下文均连贯，且整段内容围绕 Kerckhoffs 原则展开，故可确认密钥正确．

  #strong[程序实现与运行．]

  为使破译过程可以复现，我使用 Python 标准库编写了程序 `theory/01/src/main.py`，输入密文保存为 `theory/01/src/5-ciphertext.txt`．程序的主要步骤与上述分析一一对应：

  + `normalize` 仅保留英文字母并转换为大写；

  + `index_of_coincidence` 和 `average_column_ic` 计算总体及各候选周期的平均重合指数；

  + `guess_key_length` 从 $1$ 至 $20$ 检查候选周期．由于真实周期的倍数通常也会出现较高的重合指数，程序选取平均重合指数首次达到 $0.06$ 的最短周期；

  + `recover_key` 将各列视作 Caesar 密码，对每列的 $26$ 种位移进行卡方检验；

  + `decrypt` 根据恢复出的周期密钥完成整段 Vigenère 解密．

  在项目根目录运行：

  ```sh
  python3 theory/01/src/main.py theory/01/src/5-ciphertext.txt
  ```

  程序给出的关键输出为：

  ```text
  Ciphertext length: 660
  Overall IC: 0.043261
  Average column IC:
     6: 0.068112
    12: 0.068350
    18: 0.072792
  Selected key length: 6
  Column shifts:
    column 1:  2 (C), chi^2=42.452
    column 2:  8 (I), chi^2=19.776
    column 3: 15 (P), chi^2=25.019
    column 4:  7 (H), chi^2=49.165
    column 5:  4 (E), chi^2=52.584
    column 6: 17 (R), chi^2=24.489
  Recovered key: CIPHER
  ```

  程序随后输出完整的无空格大写明文．从候选长度、六列位移到最终密钥均由程序根据密文计算得到；参数 `--key-length` 仅用于需要人工指定周期时进行复核，本次运行未使用该参数．

  #strong[恢复的明文．]

  #quote(block: true)[
    One of the most important of these, known simply as Kerckhoffs' principle, was: "The cipher method must not be required to be secret, and it must be able to fall into the hands of the enemy without inconvenience."

    That is, an encryption scheme should be designed to be secure even if an eavesdropper knows all the details of the scheme, so long as the attacker does not know the key being used. Stated differently, security should not rely on the encryption scheme being secret; instead, Kerckhoffs' principle demands that security rely solely on secrecy of the key.

    Nowadays, Kerckhoffs' principle is understood as advocating that the entire cryptographic design process be made completely public, in stark contrast to the notion of "security by obscurity" that suggests keeping algorithms secret improves security.
  ]
]

#problem[
  仿照 $ZZ_26$ 上的移位密码的完美保密性定理及其证明过程，给出 $ZZ_26$ 上的仿射密码的完美保密性定理，并进行证明．
][
  #strong[定理（单字符仿射密码的完美保密性）．]
  令明文空间和密文空间均为
  $
    cal(M) = cal(C) = ZZ_26,
  $
  密钥空间为
  $
    cal(K) = ZZ_26^* times ZZ_26
      = { (a, b) : a in ZZ_26^*, b in ZZ_26 },
  $
  其中 $ZZ_26^* = {a in ZZ_26 : gcd(a, 26) = 1}$．对密钥 $k = (a, b)$，加密和解密分别定义为
  $
    e_(a,b)(x) = a x + b mod 26,
    quad
    d_(a,b)(y) = a^(-1)(y - b) mod 26.
  $
  若密钥从 $cal(K)$ 中均匀、独立地随机选取，并且每个密钥只用于加密一个字符，则该密码体制具有完美保密性．

  #strong[证明．]
  因为
  $
    phi(26) = phi(2) phi(13) = 12,
  $
  所以 $|ZZ_26^*| = 12$，从而
  $
    |cal(K)| = 12 times 26 = 312.
  $

  任取明文 $x in cal(M)$ 和密文 $y in cal(C)$．对每个 $a in ZZ_26^*$，方程
  $
    y = a x + b mod 26
  $
  唯一确定
  $
    b = y - a x mod 26.
  $
  因此，对给定的 $(x, y)$，恰有 $12$ 个密钥可以把 $x$ 加密成 $y$：每个可逆的 $a$ 对应唯一的 $b$．由于所有 $312$ 个密钥等概率出现，故
  $
    Pr[C = y | M = x]
      = 12 / 312
      = 1 / 26.
  $
  该概率与明文 $x$ 无关．进一步，由全概率公式，对任意 $y in cal(C)$，
  $
    Pr[C = y]
      = sum_(x in ZZ_26) Pr[C = y | M = x] Pr[M = x]
      = 1 / 26.
  $
  于是，对任意满足 $Pr[M = x] > 0$ 的 $x$ 以及任意 $y$，由贝叶斯公式可得
  $
    Pr[M = x | C = y]
      = (Pr[C = y | M = x] Pr[M = x]) / Pr[C = y]
      = Pr[M = x].
  $
  即观察密文不会改变任一明文出现的概率，故该仿射密码对单字符消息满足 Shannon 完美保密性．
]
