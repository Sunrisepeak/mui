// The reader's tables: KaTeX's commands that are one symbol (their characters and classes, as KaTeX's
// symbols.js sets them), the large operators, the named operators, the accents, the math alphabets, the colour
// names and the commands defined as macros (KaTeX's macros.js).
module mlibs.text.math;

import std;

namespace mlibs::text::math::tables {

namespace {

constexpr AtomClass ord = AtomClass::ord, rel = AtomClass::rel, bin = AtomClass::bin, open = AtomClass::open, close = AtomClass::close,
                    punct = AtomClass::punct, inner = AtomClass::inner;

// Greek: lower case in math italic, upper case upright, as TeX sets them; the var forms italic. ⋮ and ⋱ are relations,
// as unicode-math (Unicode's math classes) has them.
constexpr std::array symbols{
    Symbol{"alpha", U"𝛼", ord}, Symbol{"beta", U"𝛽", ord}, Symbol{"gamma", U"𝛾", ord}, Symbol{"delta", U"𝛿", ord}, Symbol{"epsilon", U"𝜖", ord},
    Symbol{"varepsilon", U"𝜀", ord}, Symbol{"zeta", U"𝜁", ord}, Symbol{"eta", U"𝜂", ord}, Symbol{"theta", U"𝜃", ord}, Symbol{"vartheta", U"𝜗", ord},
    Symbol{"thetasym", U"𝜗", ord}, Symbol{"iota", U"𝜄", ord}, Symbol{"kappa", U"𝜅", ord}, Symbol{"varkappa", U"𝜘", ord}, Symbol{"lambda", U"𝜆", ord},
    Symbol{"mu", U"𝜇", ord}, Symbol{"nu", U"𝜈", ord}, Symbol{"xi", U"𝜉", ord}, Symbol{"omicron", U"𝜊", ord}, Symbol{"pi", U"𝜋", ord},
    Symbol{"varpi", U"𝜛", ord}, Symbol{"rho", U"𝜌", ord}, Symbol{"varrho", U"𝜚", ord}, Symbol{"sigma", U"𝜎", ord}, Symbol{"varsigma", U"𝜍", ord},
    Symbol{"tau", U"𝜏", ord}, Symbol{"upsilon", U"𝜐", ord}, Symbol{"phi", U"𝜙", ord}, Symbol{"varphi", U"𝜑", ord}, Symbol{"chi", U"𝜒", ord},
    Symbol{"psi", U"𝜓", ord}, Symbol{"omega", U"𝜔", ord}, Symbol{"digamma", U"ϝ", ord},
    Symbol{"Alpha", U"A", ord}, Symbol{"Beta", U"B", ord}, Symbol{"Gamma", U"Γ", ord}, Symbol{"Delta", U"Δ", ord}, Symbol{"Epsilon", U"E", ord},
    Symbol{"Zeta", U"Z", ord}, Symbol{"Eta", U"H", ord}, Symbol{"Theta", U"Θ", ord}, Symbol{"Iota", U"I", ord}, Symbol{"Kappa", U"K", ord},
    Symbol{"Lambda", U"Λ", ord}, Symbol{"Mu", U"M", ord}, Symbol{"Nu", U"N", ord}, Symbol{"Xi", U"Ξ", ord}, Symbol{"Omicron", U"O", ord},
    Symbol{"Pi", U"Π", ord}, Symbol{"Rho", U"P", ord}, Symbol{"Sigma", U"Σ", ord}, Symbol{"Tau", U"T", ord}, Symbol{"Upsilon", U"Υ", ord},
    Symbol{"Phi", U"Φ", ord}, Symbol{"Chi", U"X", ord}, Symbol{"Psi", U"Ψ", ord}, Symbol{"Omega", U"Ω", ord},
    Symbol{"varGamma", U"𝛤", ord}, Symbol{"varDelta", U"𝛥", ord}, Symbol{"varTheta", U"𝛩", ord}, Symbol{"varLambda", U"𝛬", ord},
    Symbol{"varXi", U"𝛯", ord}, Symbol{"varPi", U"𝛱", ord}, Symbol{"varSigma", U"𝛴", ord}, Symbol{"varUpsilon", U"𝛶", ord},
    Symbol{"varPhi", U"𝛷", ord}, Symbol{"varPsi", U"𝛹", ord}, Symbol{"varOmega", U"𝛺", ord},
    // Letters and symbols that are letters.
    Symbol{"aleph", U"ℵ", ord}, Symbol{"alef", U"ℵ", ord}, Symbol{"alefsym", U"ℵ", ord}, Symbol{"beth", U"ℶ", ord}, Symbol{"gimel", U"ℷ", ord},
    Symbol{"daleth", U"ℸ", ord}, Symbol{"eth", U"ð", ord}, Symbol{"Finv", U"Ⅎ", ord}, Symbol{"Game", U"⅁", ord}, Symbol{"hbar", U"ℏ", ord},
    Symbol{"hslash", U"ℏ", ord}, Symbol{"Im", U"ℑ", ord}, Symbol{"image", U"ℑ", ord}, Symbol{"Re", U"ℜ", ord}, Symbol{"real", U"ℜ", ord},
    Symbol{"imath", U"𝚤", ord}, Symbol{"jmath", U"𝚥", ord}, Symbol{"ell", U"ℓ", ord}, Symbol{"wp", U"℘", ord}, Symbol{"weierp", U"℘", ord},
    Symbol{"Bbbk", U"𝕜", ord}, Symbol{"N", U"ℕ", ord}, Symbol{"natnums", U"ℕ", ord}, Symbol{"R", U"ℝ", ord}, Symbol{"Reals", U"ℝ", ord},
    Symbol{"reals", U"ℝ", ord}, Symbol{"Z", U"ℤ", ord}, Symbol{"cnums", U"ℂ", ord}, Symbol{"Complex", U"ℂ", ord},
    Symbol{"partial", U"𝜕", ord}, Symbol{"nabla", U"∇", ord}, Symbol{"infty", U"∞", ord}, Symbol{"infin", U"∞", ord}, Symbol{"emptyset", U"∅", ord},
    Symbol{"empty", U"∅", ord}, Symbol{"varnothing", U"∅", ord}, Symbol{"prime", U"′", ord}, Symbol{"backprime", U"‵", ord},
    Symbol{"forall", U"∀", ord}, Symbol{"exists", U"∃", ord}, Symbol{"exist", U"∃", ord}, Symbol{"nexists", U"∄", ord}, Symbol{"neg", U"¬", ord},
    Symbol{"lnot", U"¬", ord}, Symbol{"complement", U"∁", ord}, Symbol{"top", U"⊤", ord}, Symbol{"bot", U"⊥", ord}, Symbol{"angle", U"∠", ord},
    Symbol{"measuredangle", U"∡", ord}, Symbol{"sphericalangle", U"∢", ord}, Symbol{"mho", U"℧", ord}, Symbol{"surd", U"√", ord},
    Symbol{"therefore", U"∴", rel}, Symbol{"because", U"∵", rel},
    // Shapes, suits, marks.
    Symbol{"triangle", U"△", ord}, Symbol{"vartriangle", U"△", rel}, Symbol{"triangledown", U"▿", ord}, Symbol{"blacktriangle", U"▲", ord},
    Symbol{"blacktriangledown", U"▼", ord}, Symbol{"blacktriangleleft", U"◀", rel}, Symbol{"blacktriangleright", U"▶", rel},
    Symbol{"square", U"□", ord}, Symbol{"Box", U"□", ord}, Symbol{"blacksquare", U"■", ord}, Symbol{"lozenge", U"◊", ord}, Symbol{"Diamond", U"◊", ord},
    Symbol{"blacklozenge", U"⧫", ord}, Symbol{"bigstar", U"★", ord}, Symbol{"diagup", U"╱", ord}, Symbol{"diagdown", U"╲", ord},
    Symbol{"clubsuit", U"♣", ord}, Symbol{"clubs", U"♣", ord}, Symbol{"diamondsuit", U"♢", ord}, Symbol{"diamonds", U"♢", ord},
    Symbol{"heartsuit", U"♡", ord}, Symbol{"hearts", U"♡", ord}, Symbol{"spadesuit", U"♠", ord}, Symbol{"spades", U"♠", ord},
    Symbol{"flat", U"♭", ord}, Symbol{"natural", U"♮", ord}, Symbol{"sharp", U"♯", ord}, Symbol{"checkmark", U"✓", ord}, Symbol{"maltese", U"✠", ord},
    Symbol{"circledR", U"®", ord}, Symbol{"circledS", U"Ⓢ", ord}, Symbol{"copyright", U"©", ord}, Symbol{"degree", U"°", ord},
    Symbol{"pounds", U"£", ord}, Symbol{"mathsterling", U"£", ord}, Symbol{"yen", U"¥", ord}, Symbol{"dag", U"†", ord}, Symbol{"dagger", U"†", bin},
    Symbol{"ddag", U"‡", ord}, Symbol{"ddagger", U"‡", bin}, Symbol{"Dagger", U"‡", bin}, Symbol{"lq", U"‘", ord}, Symbol{"rq", U"’", ord},
    Symbol{"S", U"§", ord}, Symbol{"P", U"¶", ord},
    // Dots and punctuation.
    Symbol{"ldots", U"…", inner}, Symbol{"dotsc", U"…", inner}, Symbol{"dotso", U"…", inner}, Symbol{"mathellipsis", U"…", inner},
    Symbol{"cdots", U"⋯", inner}, Symbol{"dotsb", U"⋯", inner}, Symbol{"dotsm", U"⋯", inner}, Symbol{"dotsi", U"⋯", inner}, Symbol{"vdots", U"⋮", rel},
    Symbol{"ddots", U"⋱", rel}, Symbol{"ldotp", U".", punct}, Symbol{"cdotp", U"⋅", punct},
    Symbol{"&", U"&", ord}, Symbol{"#", U"#", ord}, Symbol{"%", U"%", ord}, Symbol{"_", U"_", ord}, Symbol{"$", U"$", ord},
    // Delimiters.
    Symbol{"langle", U"⟨", open}, Symbol{"lang", U"⟨", open}, Symbol{"rangle", U"⟩", close}, Symbol{"rang", U"⟩", close}, Symbol{"lbrace", U"{", open},
    Symbol{"rbrace", U"}", close}, Symbol{"{", U"{", open}, Symbol{"}", U"}", close}, Symbol{"lbrack", U"[", open}, Symbol{"rbrack", U"]", close},
    Symbol{"lparen", U"(", open}, Symbol{"rparen", U")", close}, Symbol{"lfloor", U"⌊", open}, Symbol{"rfloor", U"⌋", close}, Symbol{"lceil", U"⌈", open},
    Symbol{"rceil", U"⌉", close}, Symbol{"lBrace", U"⦃", open}, Symbol{"rBrace", U"⦄", close}, Symbol{"lgroup", U"⟮", open}, Symbol{"rgroup", U"⟯", close},
    Symbol{"llbracket", U"⟦", open}, Symbol{"rrbracket", U"⟧", close}, Symbol{"lmoustache", U"⎰", open}, Symbol{"rmoustache", U"⎱", close},
    Symbol{"ulcorner", U"⌜", open}, Symbol{"urcorner", U"⌝", close}, Symbol{"llcorner", U"⌞", open}, Symbol{"lrcorner", U"⌟", close},
    Symbol{"vert", U"|", ord}, Symbol{"Vert", U"‖", ord}, Symbol{"|", U"‖", ord}, Symbol{"lvert", U"|", open}, Symbol{"rvert", U"|", close},
    Symbol{"lVert", U"‖", open}, Symbol{"rVert", U"‖", close}, Symbol{"backslash", U"\\", ord}, Symbol{"lt", U"<", rel}, Symbol{"gt", U">", rel},
    // Relations.
    Symbol{"leq", U"≤", rel}, Symbol{"le", U"≤", rel}, Symbol{"geq", U"≥", rel}, Symbol{"ge", U"≥", rel}, Symbol{"leqq", U"≦", rel}, Symbol{"geqq", U"≧", rel},
    Symbol{"leqslant", U"⩽", rel}, Symbol{"geqslant", U"⩾", rel}, Symbol{"eqslantless", U"⪕", rel}, Symbol{"eqslantgtr", U"⪖", rel},
    Symbol{"lesssim", U"≲", rel}, Symbol{"gtrsim", U"≳", rel}, Symbol{"lessapprox", U"⪅", rel}, Symbol{"gtrapprox", U"⪆", rel},
    Symbol{"lessgtr", U"≶", rel}, Symbol{"gtrless", U"≷", rel}, Symbol{"lesseqgtr", U"⋚", rel}, Symbol{"gtreqless", U"⋛", rel},
    Symbol{"lesseqqgtr", U"⪋", rel}, Symbol{"gtreqqless", U"⪌", rel}, Symbol{"ll", U"≪", rel}, Symbol{"gg", U"≫", rel}, Symbol{"lll", U"⋘", rel},
    Symbol{"llless", U"⋘", rel}, Symbol{"ggg", U"⋙", rel}, Symbol{"gggtr", U"⋙", rel}, Symbol{"lessdot", U"⋖", bin}, Symbol{"gtrdot", U"⋗", bin},
    Symbol{"neq", U"≠", rel}, Symbol{"ne", U"≠", rel}, Symbol{"approx", U"≈", rel}, Symbol{"thickapprox", U"≈", rel}, Symbol{"approxeq", U"≊", rel},
    Symbol{"equiv", U"≡", rel}, Symbol{"sim", U"∼", rel}, Symbol{"thicksim", U"∼", rel}, Symbol{"simeq", U"≃", rel}, Symbol{"backsim", U"∽", rel},
    Symbol{"backsimeq", U"⋍", rel}, Symbol{"eqsim", U"≂", rel}, Symbol{"cong", U"≅", rel}, Symbol{"asymp", U"≍", rel}, Symbol{"propto", U"∝", rel},
    Symbol{"varpropto", U"∝", rel}, Symbol{"doteq", U"≐", rel}, Symbol{"Doteq", U"≑", rel}, Symbol{"doteqdot", U"≑", rel},
    Symbol{"fallingdotseq", U"≒", rel}, Symbol{"risingdotseq", U"≓", rel}, Symbol{"circeq", U"≗", rel}, Symbol{"eqcirc", U"≖", rel},
    Symbol{"triangleq", U"≜", rel}, Symbol{"bumpeq", U"≏", rel}, Symbol{"Bumpeq", U"≎", rel}, Symbol{"between", U"≬", rel},
    Symbol{"prec", U"≺", rel}, Symbol{"succ", U"≻", rel}, Symbol{"preceq", U"⪯", rel}, Symbol{"succeq", U"⪰", rel}, Symbol{"preccurlyeq", U"≼", rel},
    Symbol{"succcurlyeq", U"≽", rel}, Symbol{"curlyeqprec", U"⋞", rel}, Symbol{"curlyeqsucc", U"⋟", rel}, Symbol{"precsim", U"≾", rel},
    Symbol{"succsim", U"≿", rel}, Symbol{"precapprox", U"⪷", rel}, Symbol{"succapprox", U"⪸", rel},
    Symbol{"in", U"∈", rel}, Symbol{"isin", U"∈", rel}, Symbol{"ni", U"∋", rel}, Symbol{"owns", U"∋", rel}, Symbol{"backepsilon", U"∍", rel},
    Symbol{"notin", U"∉", rel}, Symbol{"notni", U"∌", rel},
    Symbol{"subset", U"⊂", rel}, Symbol{"sub", U"⊂", rel}, Symbol{"supset", U"⊃", rel}, Symbol{"subseteq", U"⊆", rel}, Symbol{"sube", U"⊆", rel},
    Symbol{"supseteq", U"⊇", rel}, Symbol{"supe", U"⊇", rel}, Symbol{"subseteqq", U"⫅", rel}, Symbol{"supseteqq", U"⫆", rel},
    Symbol{"Subset", U"⋐", rel}, Symbol{"Supset", U"⋑", rel}, Symbol{"sqsubset", U"⊏", rel}, Symbol{"sqsupset", U"⊐", rel},
    Symbol{"sqsubseteq", U"⊑", rel}, Symbol{"sqsupseteq", U"⊒", rel},
    Symbol{"mid", U"∣", rel}, Symbol{"shortmid", U"∣", rel}, Symbol{"parallel", U"∥", rel}, Symbol{"shortparallel", U"∥", rel},
    Symbol{"perp", U"⊥", rel}, Symbol{"vdash", U"⊢", rel}, Symbol{"dashv", U"⊣", rel}, Symbol{"vDash", U"⊨", rel}, Symbol{"models", U"⊨", rel},
    Symbol{"Vdash", U"⊩", rel}, Symbol{"Vvdash", U"⊪", rel}, Symbol{"smile", U"⌣", rel}, Symbol{"frown", U"⌢", rel}, Symbol{"smallsmile", U"⌣", rel},
    Symbol{"smallfrown", U"⌢", rel}, Symbol{"bowtie", U"⋈", rel}, Symbol{"Join", U"⋈", rel}, Symbol{"multimap", U"⊸", rel},
    Symbol{"pitchfork", U"⋔", rel}, Symbol{"imageof", U"⊷", rel}, Symbol{"origof", U"⊶", rel},
    Symbol{"vartriangleleft", U"⊲", rel}, Symbol{"vartriangleright", U"⊳", rel}, Symbol{"trianglelefteq", U"⊴", rel},
    Symbol{"trianglerighteq", U"⊵", rel},
    // Colons with relations (mathtools' as KaTeX has them), the colon centred on the axis (∶ ∷).
    Symbol{"vcentcolon", U"∶", rel}, Symbol{"ratio", U"∶", rel}, Symbol{"dblcolon", U"∷", rel}, Symbol{"coloncolon", U"∷", rel},
    Symbol{"colonequals", U"∶=", rel}, Symbol{"coloneqq", U"∶=", rel}, Symbol{"Coloneqq", U"∷=", rel}, Symbol{"coloncolonequals", U"∷=", rel},
    Symbol{"coloneq", U"∶−", rel}, Symbol{"colonminus", U"∶−", rel}, Symbol{"Coloneq", U"∷−", rel}, Symbol{"coloncolonminus", U"∷−", rel},
    Symbol{"equalscolon", U"=∶", rel}, Symbol{"eqqcolon", U"=∶", rel}, Symbol{"Eqqcolon", U"=∷", rel}, Symbol{"equalscoloncolon", U"=∷", rel},
    Symbol{"eqcolon", U"−∶", rel}, Symbol{"minuscolon", U"−∶", rel}, Symbol{"Eqcolon", U"−∷", rel}, Symbol{"minuscoloncolon", U"−∷", rel},
    Symbol{"colonapprox", U"∶≈", rel}, Symbol{"Colonapprox", U"∷≈", rel}, Symbol{"coloncolonapprox", U"∷≈", rel},
    Symbol{"approxcolon", U"≈∶", rel}, Symbol{"approxcoloncolon", U"≈∷", rel}, Symbol{"colonsim", U"∶∼", rel}, Symbol{"Colonsim", U"∷∼", rel},
    Symbol{"coloncolonsim", U"∷∼", rel}, Symbol{"simcolon", U"∼∶", rel}, Symbol{"simcoloncolon", U"∼∷", rel},
    // Negated relations.
    Symbol{"nless", U"≮", rel}, Symbol{"ngtr", U"≯", rel}, Symbol{"nleq", U"≰", rel}, Symbol{"ngeq", U"≱", rel}, Symbol{"nleqq", U"≦̸", rel},
    Symbol{"ngeqq", U"≧̸", rel}, Symbol{"nleqslant", U"⩽̸", rel}, Symbol{"ngeqslant", U"⩾̸", rel}, Symbol{"lneq", U"⪇", rel}, Symbol{"gneq", U"⪈", rel},
    Symbol{"lneqq", U"≨", rel}, Symbol{"gneqq", U"≩", rel}, Symbol{"lvertneqq", U"≨", rel}, Symbol{"gvertneqq", U"≩", rel}, Symbol{"lnsim", U"⋦", rel},
    Symbol{"gnsim", U"⋧", rel}, Symbol{"lnapprox", U"⪉", rel}, Symbol{"gnapprox", U"⪊", rel}, Symbol{"nprec", U"⊀", rel}, Symbol{"nsucc", U"⊁", rel},
    Symbol{"npreceq", U"⋠", rel}, Symbol{"nsucceq", U"⋡", rel}, Symbol{"precneqq", U"⪵", rel}, Symbol{"succneqq", U"⪶", rel},
    Symbol{"precnsim", U"⋨", rel}, Symbol{"succnsim", U"⋩", rel}, Symbol{"precnapprox", U"⪹", rel}, Symbol{"succnapprox", U"⪺", rel},
    Symbol{"nsim", U"≁", rel}, Symbol{"ncong", U"≇", rel}, Symbol{"nmid", U"∤", rel}, Symbol{"nshortmid", U"∤", rel}, Symbol{"nparallel", U"∦", rel},
    Symbol{"nshortparallel", U"∦", rel}, Symbol{"nvdash", U"⊬", rel}, Symbol{"nvDash", U"⊭", rel}, Symbol{"nVdash", U"⊮", rel},
    Symbol{"nVDash", U"⊯", rel}, Symbol{"ntriangleleft", U"⋪", rel}, Symbol{"ntriangleright", U"⋫", rel}, Symbol{"ntrianglelefteq", U"⋬", rel},
    Symbol{"ntrianglerighteq", U"⋭", rel}, Symbol{"nsubseteq", U"⊈", rel}, Symbol{"nsupseteq", U"⊉", rel}, Symbol{"nsubseteqq", U"⫅̸", rel},
    Symbol{"nsupseteqq", U"⫆̸", rel}, Symbol{"subsetneq", U"⊊", rel}, Symbol{"supsetneq", U"⊋", rel}, Symbol{"varsubsetneq", U"⊊", rel},
    Symbol{"varsupsetneq", U"⊋", rel}, Symbol{"subsetneqq", U"⫋", rel}, Symbol{"supsetneqq", U"⫌", rel}, Symbol{"varsubsetneqq", U"⫋", rel},
    Symbol{"varsupsetneqq", U"⫌", rel},
    // Arrows: relations.
    Symbol{"to", U"→", rel}, Symbol{"rightarrow", U"→", rel}, Symbol{"rarr", U"→", rel}, Symbol{"gets", U"←", rel}, Symbol{"leftarrow", U"←", rel},
    Symbol{"larr", U"←", rel}, Symbol{"leftrightarrow", U"↔", rel}, Symbol{"harr", U"↔", rel}, Symbol{"lrarr", U"↔", rel},
    Symbol{"Rightarrow", U"⇒", rel}, Symbol{"Rarr", U"⇒", rel}, Symbol{"rArr", U"⇒", rel}, Symbol{"Leftarrow", U"⇐", rel}, Symbol{"Larr", U"⇐", rel},
    Symbol{"lArr", U"⇐", rel}, Symbol{"Leftrightarrow", U"⇔", rel}, Symbol{"Harr", U"⇔", rel}, Symbol{"hArr", U"⇔", rel}, Symbol{"Lrarr", U"⇔", rel},
    Symbol{"lrArr", U"⇔", rel}, Symbol{"uparrow", U"↑", rel}, Symbol{"uarr", U"↑", rel}, Symbol{"downarrow", U"↓", rel}, Symbol{"darr", U"↓", rel},
    Symbol{"updownarrow", U"↕", rel}, Symbol{"Uparrow", U"⇑", rel}, Symbol{"Uarr", U"⇑", rel}, Symbol{"uArr", U"⇑", rel},
    Symbol{"Downarrow", U"⇓", rel}, Symbol{"Darr", U"⇓", rel}, Symbol{"dArr", U"⇓", rel}, Symbol{"Updownarrow", U"⇕", rel},
    Symbol{"longrightarrow", U"⟶", rel}, Symbol{"longleftarrow", U"⟵", rel}, Symbol{"longleftrightarrow", U"⟷", rel},
    Symbol{"Longrightarrow", U"⟹", rel}, Symbol{"Longleftarrow", U"⟸", rel}, Symbol{"Longleftrightarrow", U"⟺", rel},
    Symbol{"mapsto", U"↦", rel}, Symbol{"longmapsto", U"⟼", rel}, Symbol{"mapsfrom", U"↤", rel}, Symbol{"hookrightarrow", U"↪", rel},
    Symbol{"hookleftarrow", U"↩", rel}, Symbol{"nearrow", U"↗", rel}, Symbol{"searrow", U"↘", rel}, Symbol{"swarrow", U"↙", rel},
    Symbol{"nwarrow", U"↖", rel}, Symbol{"rightharpoonup", U"⇀", rel}, Symbol{"rightharpoondown", U"⇁", rel}, Symbol{"leftharpoonup", U"↼", rel},
    Symbol{"leftharpoondown", U"↽", rel}, Symbol{"upharpoonleft", U"↿", rel}, Symbol{"upharpoonright", U"↾", rel}, Symbol{"restriction", U"↾", rel},
    Symbol{"downharpoonleft", U"⇃", rel}, Symbol{"downharpoonright", U"⇂", rel}, Symbol{"rightleftharpoons", U"⇌", rel},
    Symbol{"leftrightharpoons", U"⇋", rel}, Symbol{"rightleftarrows", U"⇄", rel}, Symbol{"leftrightarrows", U"⇆", rel},
    Symbol{"rightrightarrows", U"⇉", rel}, Symbol{"leftleftarrows", U"⇇", rel}, Symbol{"upuparrows", U"⇈", rel}, Symbol{"downdownarrows", U"⇊", rel},
    Symbol{"Rrightarrow", U"⇛", rel}, Symbol{"Lleftarrow", U"⇚", rel}, Symbol{"twoheadrightarrow", U"↠", rel}, Symbol{"twoheadleftarrow", U"↞", rel},
    Symbol{"rightarrowtail", U"↣", rel}, Symbol{"leftarrowtail", U"↢", rel}, Symbol{"looparrowright", U"↬", rel}, Symbol{"looparrowleft", U"↫", rel},
    Symbol{"curvearrowright", U"↷", rel}, Symbol{"curvearrowleft", U"↶", rel}, Symbol{"circlearrowright", U"↻", rel},
    Symbol{"circlearrowleft", U"↺", rel}, Symbol{"Rsh", U"↱", rel}, Symbol{"Lsh", U"↰", rel}, Symbol{"rightsquigarrow", U"⇝", rel},
    Symbol{"leadsto", U"⇝", rel}, Symbol{"leftrightsquigarrow", U"↭", rel}, Symbol{"dashrightarrow", U"⇢", rel}, Symbol{"dashleftarrow", U"⇠", rel},
    Symbol{"nrightarrow", U"↛", rel}, Symbol{"nleftarrow", U"↚", rel}, Symbol{"nleftrightarrow", U"↮", rel}, Symbol{"nRightarrow", U"⇏", rel},
    Symbol{"nLeftarrow", U"⇍", rel}, Symbol{"nLeftrightarrow", U"⇎", rel},
    // Binary operators.
    Symbol{"cdot", U"⋅", bin}, Symbol{"sdot", U"⋅", bin}, Symbol{"centerdot", U"⋅", bin}, Symbol{"times", U"×", bin}, Symbol{"div", U"÷", bin},
    Symbol{"pm", U"±", bin}, Symbol{"plusmn", U"±", bin}, Symbol{"mp", U"∓", bin}, Symbol{"cup", U"∪", bin}, Symbol{"cap", U"∩", bin},
    Symbol{"Cup", U"⋓", bin}, Symbol{"Cap", U"⋒", bin}, Symbol{"doublecup", U"⋓", bin}, Symbol{"doublecap", U"⋒", bin}, Symbol{"uplus", U"⊎", bin},
    Symbol{"sqcup", U"⊔", bin}, Symbol{"sqcap", U"⊓", bin}, Symbol{"circ", U"∘", bin}, Symbol{"bullet", U"∙", bin}, Symbol{"ast", U"∗", bin},
    Symbol{"star", U"⋆", bin}, Symbol{"diamond", U"⋄", bin}, Symbol{"bigcirc", U"◯", bin}, Symbol{"oplus", U"⊕", bin}, Symbol{"ominus", U"⊖", bin},
    Symbol{"otimes", U"⊗", bin}, Symbol{"oslash", U"⊘", bin}, Symbol{"odot", U"⊙", bin}, Symbol{"circledast", U"⊛", bin},
    Symbol{"circledcirc", U"⊚", bin}, Symbol{"circleddash", U"⊝", bin}, Symbol{"boxplus", U"⊞", bin}, Symbol{"boxminus", U"⊟", bin},
    Symbol{"boxtimes", U"⊠", bin}, Symbol{"boxdot", U"⊡", bin}, Symbol{"wedge", U"∧", bin}, Symbol{"land", U"∧", bin}, Symbol{"vee", U"∨", bin},
    Symbol{"lor", U"∨", bin}, Symbol{"barwedge", U"⊼", bin}, Symbol{"veebar", U"⊻", bin}, Symbol{"doublebarwedge", U"⩞", bin},
    Symbol{"curlywedge", U"⋏", bin}, Symbol{"curlyvee", U"⋎", bin}, Symbol{"setminus", U"∖", bin}, Symbol{"smallsetminus", U"∖", bin},
    Symbol{"amalg", U"⨿", bin}, Symbol{"wr", U"≀", bin}, Symbol{"intercal", U"⊺", bin}, Symbol{"dotplus", U"∔", bin}, Symbol{"divideontimes", U"⋇", bin},
    Symbol{"ltimes", U"⋉", bin}, Symbol{"rtimes", U"⋊", bin}, Symbol{"leftthreetimes", U"⋋", bin}, Symbol{"rightthreetimes", U"⋌", bin},
    Symbol{"lhd", U"⊲", bin}, Symbol{"rhd", U"⊳", bin}, Symbol{"unlhd", U"⊴", bin}, Symbol{"unrhd", U"⊵", bin}, Symbol{"triangleleft", U"◃", bin},
    Symbol{"triangleright", U"▹", bin}, Symbol{"bigtriangleup", U"△", bin}, Symbol{"bigtriangledown", U"▽", bin}, Symbol{"minuso", U"⦵", bin},
    Symbol{"And", U"&", bin},
};

constexpr std::array operators{
    Operator{"sum", U'∑', true, true},      Operator{"prod", U'∏', true, true},      Operator{"coprod", U'∐', true, true},
    Operator{"bigcup", U'⋃', true, true},   Operator{"bigcap", U'⋂', true, true},    Operator{"bigvee", U'⋁', true, true},
    Operator{"bigwedge", U'⋀', true, true}, Operator{"bigodot", U'⨀', true, true},   Operator{"bigoplus", U'⨁', true, true},
    Operator{"bigotimes", U'⨂', true, true}, Operator{"bigsqcup", U'⨆', true, true}, Operator{"biguplus", U'⨄', true, true},
    Operator{"int", U'∫', false, true},     Operator{"intop", U'∫', true, true},     Operator{"smallint", U'∫', false, false},
    Operator{"iint", U'∬', false, true},    Operator{"iiint", U'∭', false, true},    Operator{"oint", U'∮', false, true},
    Operator{"oiint", U'∯', false, true},   Operator{"oiiint", U'∰', false, true},
};

// Named operators, upright: those that take limits below in display style, and functions. A thin space where the
// name has two words.
constexpr std::array functions{
    Function{"lim", "lim", true}, Function{"max", "max", true}, Function{"min", "min", true}, Function{"sup", "sup", true},
    Function{"inf", "inf", true}, Function{"det", "det", true}, Function{"gcd", "gcd", true}, Function{"Pr", "Pr", true},
    Function{"liminf", "lim inf", true}, Function{"limsup", "lim sup", true}, Function{"argmax", "arg max", true},
    Function{"argmin", "arg min", true}, Function{"injlim", "inj lim", true}, Function{"projlim", "proj lim", true},
    Function{"plim", "plim", true},
    Function{"sin", "sin", false}, Function{"cos", "cos", false}, Function{"tan", "tan", false}, Function{"cot", "cot", false},
    Function{"sec", "sec", false}, Function{"csc", "csc", false}, Function{"log", "log", false}, Function{"ln", "ln", false},
    Function{"lg", "lg", false}, Function{"exp", "exp", false}, Function{"arcsin", "arcsin", false}, Function{"arccos", "arccos", false},
    Function{"arctan", "arctan", false}, Function{"arcctg", "arcctg", false}, Function{"arctg", "arctg", false},
    Function{"sinh", "sinh", false}, Function{"cosh", "cosh", false}, Function{"tanh", "tanh", false}, Function{"coth", "coth", false},
    Function{"sh", "sh", false}, Function{"ch", "ch", false}, Function{"th", "th", false}, Function{"cth", "cth", false},
    Function{"tg", "tg", false}, Function{"ctg", "ctg", false}, Function{"cotg", "cotg", false}, Function{"cosec", "cosec", false},
    Function{"arg", "arg", false}, Function{"deg", "deg", false}, Function{"dim", "dim", false}, Function{"hom", "hom", false},
    Function{"ker", "ker", false},
};

// Accents over their base: the mark (a combining character), and whether it grows across a wide base.
constexpr std::array accents{
    Accent{"hat", U'̂', false},     Accent{"widehat", U'̂', true}, Accent{"check", U'̌', false},
    Accent{"widecheck", U'̌', true}, Accent{"tilde", U'̃', false}, Accent{"widetilde", U'̃', true},
    Accent{"bar", U'̄', false},     Accent{"vec", U'⃗', false},     Accent{"dot", U'̇', false},
    Accent{"ddot", U'̈', false},    Accent{"dddot", U'⃛', false},   Accent{"ddddot", U'⃜', false},
    Accent{"breve", U'̆', false},   Accent{"acute", U'́', false},   Accent{"grave", U'̀', false},
    Accent{"mathring", U'̊', false},
    // Arrows and braces over and under, stretched across their base (unicode-math's wide accents).
    Accent{"overrightarrow", U'⃗', true},      Accent{"overleftarrow", U'⃖', true},       Accent{"overleftrightarrow", U'⃡', true},
    Accent{"overrightharpoon", U'⃑', true},    Accent{"overleftharpoon", U'⃐', true},     Accent{"underrightarrow", U'⃯', true, true},
    Accent{"underleftarrow", U'⃮', true, true}, Accent{"underleftrightarrow", U'͍', true, true}, Accent{"utilde", U'̰', true, true},
    Accent{"overbrace", U'⏞', true, false, true}, Accent{"underbrace", U'⏟', true, true, true},
    Accent{"overbracket", U'⎴', true, false, true}, Accent{"underbracket", U'⎵', true, true, true},
};

// Text-mode accents (\'{e}): the combining mark after the letter.
constexpr std::array<std::pair<std::string_view, char32_t>, 13> text_accents{{
    {"'", U'́'}, {"`", U'̀'}, {"^", U'̂'}, {"\"", U'̈'}, {"~", U'̃'}, {"=", U'̄'}, {".", U'̇'},
    {"u", U'̆'}, {"v", U'̌'}, {"H", U'̋'}, {"r", U'̊'}, {"c", U'̧'}, {"k", U'̨'},
}};

// CSS's colour names (KaTeX takes any CSS colour), 0xRRGGBB.
constexpr std::array<std::pair<std::string_view, std::uint32_t>, 148> colours{{
    {"aliceblue", 0xf0f8ff}, {"antiquewhite", 0xfaebd7}, {"aqua", 0x00ffff}, {"aquamarine", 0x7fffd4}, {"azure", 0xf0ffff},
    {"beige", 0xf5f5dc}, {"bisque", 0xffe4c4}, {"black", 0x000000}, {"blanchedalmond", 0xffebcd}, {"blue", 0x0000ff},
    {"blueviolet", 0x8a2be2}, {"brown", 0xa52a2a}, {"burlywood", 0xdeb887}, {"cadetblue", 0x5f9ea0}, {"chartreuse", 0x7fff00},
    {"chocolate", 0xd2691e}, {"coral", 0xff7f50}, {"cornflowerblue", 0x6495ed}, {"cornsilk", 0xfff8dc}, {"crimson", 0xdc143c},
    {"cyan", 0x00ffff}, {"darkblue", 0x00008b}, {"darkcyan", 0x008b8b}, {"darkgoldenrod", 0xb8860b}, {"darkgray", 0xa9a9a9},
    {"darkgreen", 0x006400}, {"darkgrey", 0xa9a9a9}, {"darkkhaki", 0xbdb76b}, {"darkmagenta", 0x8b008b}, {"darkolivegreen", 0x556b2f},
    {"darkorange", 0xff8c00}, {"darkorchid", 0x9932cc}, {"darkred", 0x8b0000}, {"darksalmon", 0xe9967a}, {"darkseagreen", 0x8fbc8f},
    {"darkslateblue", 0x483d8b}, {"darkslategray", 0x2f4f4f}, {"darkslategrey", 0x2f4f4f}, {"darkturquoise", 0x00ced1},
    {"darkviolet", 0x9400d3}, {"deeppink", 0xff1493}, {"deepskyblue", 0x00bfff}, {"dimgray", 0x696969}, {"dimgrey", 0x696969},
    {"dodgerblue", 0x1e90ff}, {"firebrick", 0xb22222}, {"floralwhite", 0xfffaf0}, {"forestgreen", 0x228b22}, {"fuchsia", 0xff00ff},
    {"gainsboro", 0xdcdcdc}, {"ghostwhite", 0xf8f8ff}, {"gold", 0xffd700}, {"goldenrod", 0xdaa520}, {"gray", 0x808080},
    {"green", 0x008000}, {"greenyellow", 0xadff2f}, {"grey", 0x808080}, {"honeydew", 0xf0fff0}, {"hotpink", 0xff69b4},
    {"indianred", 0xcd5c5c}, {"indigo", 0x4b0082}, {"ivory", 0xfffff0}, {"khaki", 0xf0e68c}, {"lavender", 0xe6e6fa},
    {"lavenderblush", 0xfff0f5}, {"lawngreen", 0x7cfc00}, {"lemonchiffon", 0xfffacd}, {"lightblue", 0xadd8e6}, {"lightcoral", 0xf08080},
    {"lightcyan", 0xe0ffff}, {"lightgoldenrodyellow", 0xfafad2}, {"lightgray", 0xd3d3d3}, {"lightgreen", 0x90ee90},
    {"lightgrey", 0xd3d3d3}, {"lightpink", 0xffb6c1}, {"lightsalmon", 0xffa07a}, {"lightseagreen", 0x20b2aa},
    {"lightskyblue", 0x87cefa}, {"lightslategray", 0x778899}, {"lightslategrey", 0x778899}, {"lightsteelblue", 0xb0c4de},
    {"lightyellow", 0xffffe0}, {"lime", 0x00ff00}, {"limegreen", 0x32cd32}, {"linen", 0xfaf0e6}, {"magenta", 0xff00ff},
    {"maroon", 0x800000}, {"mediumaquamarine", 0x66cdaa}, {"mediumblue", 0x0000cd}, {"mediumorchid", 0xba55d3},
    {"mediumpurple", 0x9370db}, {"mediumseagreen", 0x3cb371}, {"mediumslateblue", 0x7b68ee}, {"mediumspringgreen", 0x00fa9a},
    {"mediumturquoise", 0x48d1cc}, {"mediumvioletred", 0xc71585}, {"midnightblue", 0x191970}, {"mintcream", 0xf5fffa},
    {"mistyrose", 0xffe4e1}, {"moccasin", 0xffe4b5}, {"navajowhite", 0xffdead}, {"navy", 0x000080}, {"oldlace", 0xfdf5e6},
    {"olive", 0x808000}, {"olivedrab", 0x6b8e23}, {"orange", 0xffa500}, {"orangered", 0xff4500}, {"orchid", 0xda70d6},
    {"palegoldenrod", 0xeee8aa}, {"palegreen", 0x98fb98}, {"paleturquoise", 0xafeeee}, {"palevioletred", 0xdb7093},
    {"papayawhip", 0xffefd5}, {"peachpuff", 0xffdab9}, {"peru", 0xcd853f}, {"pink", 0xffc0cb}, {"plum", 0xdda0dd},
    {"powderblue", 0xb0e0e6}, {"purple", 0x800080}, {"rebeccapurple", 0x663399}, {"red", 0xff0000}, {"rosybrown", 0xbc8f8f},
    {"royalblue", 0x4169e1}, {"saddlebrown", 0x8b4513}, {"salmon", 0xfa8072}, {"sandybrown", 0xf4a460}, {"seagreen", 0x2e8b57},
    {"seashell", 0xfff5ee}, {"sienna", 0xa0522d}, {"silver", 0xc0c0c0}, {"skyblue", 0x87ceeb}, {"slateblue", 0x6a5acd},
    {"slategray", 0x708090}, {"slategrey", 0x708090}, {"snow", 0xfffafa}, {"springgreen", 0x00ff7f}, {"steelblue", 0x4682b4},
    {"tan", 0xd2b48c}, {"teal", 0x008080}, {"thistle", 0xd8bfd8}, {"tomato", 0xff6347}, {"turquoise", 0x40e0d0},
    {"violet", 0xee82ee}, {"wheat", 0xf5deb3}, {"white", 0xffffff}, {"whitesmoke", 0xf5f5f5}, {"yellow", 0xffff00},
    {"yellowgreen", 0x9acd32},
}};

}  // namespace

const Symbol* symbol(std::string_view name) noexcept {
    const auto found = std::ranges::find(symbols, name, &Symbol::name);
    return found == symbols.end() ? nullptr : &*found;
}

std::optional<AtomClass> class_of_code(char32_t code) noexcept {
    for (const auto& one : symbols)
        if (one.text.size() == 1 && one.text.front() == code) return one.atom;
    return std::nullopt;
}

const Operator* large_operator(std::string_view name) noexcept {
    const auto found = std::ranges::find(operators, name, &Operator::name);
    return found == operators.end() ? nullptr : &*found;
}

const Operator* large_operator_of(char32_t code) noexcept {
    const auto found = std::ranges::find(operators, code, &Operator::code);
    return found == operators.end() ? nullptr : &*found;
}

const Function* function(std::string_view name) noexcept {
    const auto found = std::ranges::find(functions, name, &Function::name);
    return found == functions.end() ? nullptr : &*found;
}

const Accent* accent(std::string_view name) noexcept {
    const auto found = std::ranges::find(accents, name, &Accent::name);
    return found == accents.end() ? nullptr : &*found;
}

std::optional<char32_t> text_accent(std::string_view name) noexcept {
    const auto found = std::ranges::find(text_accents, name, &std::pair<std::string_view, char32_t>::first);
    return found == text_accents.end() ? std::nullopt : std::optional<char32_t>(found->second);
}

std::optional<std::uint32_t> colour(std::string_view name) noexcept {
    // #rgb, #rrggbb, #rrggbbaa; rrggbb (KaTeX's \color takes it without the hash); or a CSS name.
    std::string_view digits = name.starts_with('#') ? name.substr(1) : name;
    const bool hexadecimal = !digits.empty() && std::ranges::all_of(digits, [](char one) { return std::isxdigit(static_cast<unsigned char>(one)) != 0; });
    if (hexadecimal && (digits.size() == 3 || digits.size() == 6 || digits.size() == 8) && (name.starts_with('#') || digits.size() == 6)) {
        std::uint32_t value = 0;
        std::from_chars(digits.data(), digits.data() + digits.size(), value, 16);
        if (digits.size() == 3)
            value = (value >> 8 & 0xf) * 0x110000 + (value >> 4 & 0xf) * 0x1100 + (value & 0xf) * 0x11;
        return digits.size() == 8 ? value : value << 8 | 0xff;
    }
    std::string lower(name);
    std::ranges::transform(lower, lower.begin(), [](unsigned char one) { return static_cast<char>(std::tolower(one)); });
    const auto found = std::ranges::find(colours, std::string_view(lower), &std::pair<std::string_view, std::uint32_t>::first);
    if (found == colours.end()) return std::nullopt;
    return found->second << 8 | 0xff;
}

// A math alphabet's letter: the character `code` set in `font`, or `code` where the alphabet has none.
char32_t in_font(char32_t code, Font font) noexcept {
    const bool upper = code >= U'A' && code <= U'Z', lower = code >= U'a' && code <= U'z', digit = code >= U'0' && code <= U'9';
    const auto letter = [&](char32_t capitals, char32_t smalls) -> char32_t {
        return upper ? capitals + (code - U'A') : lower ? smalls + (code - U'a') : code;
    };
    // The letters of an alphabet Unicode places in the Letterlike Symbols block.
    const auto except = [&](std::u32string_view letters, std::u32string_view instead, char32_t made) -> char32_t {
        const auto at = letters.find(code);
        return at == std::u32string_view::npos ? made : instead[at];
    };
    switch (font) {
        case Font::normal: return code;
        case Font::upright: return code;
        case Font::italic: return code == U'h' ? U'ℎ' : letter(U'\U0001D434', U'\U0001D44E');
        case Font::bold:
            if (digit) return U'\U0001D7CE' + (code - U'0');
            return letter(U'\U0001D400', U'\U0001D41A');
        case Font::bold_italic:
            if (digit) return U'\U0001D7CE' + (code - U'0');
            if (code >= U'\U0001D6FC' && code <= U'\U0001D71B') return code - U'\U0001D6FC' + U'\U0001D736';  // Greek
            if (code >= U'Α' && code <= U'Ω') return code - U'Α' + U'\U0001D71C';
            return letter(U'\U0001D468', U'\U0001D482');
        case Font::double_struck:
            if (digit) return U'\U0001D7D8' + (code - U'0');
            return except(U"CHNPQRZ", U"ℂℍℕℙℚℝℤ", letter(U'\U0001D538', U'\U0001D552'));
        case Font::script:
            return except(U"BEFHILMRego", U"ℬℰℱℋℐℒℳℛℯℊℴ", letter(U'\U0001D49C', U'\U0001D4B6'));
        case Font::fraktur:
            return except(U"CHIRZ", U"ℭℌℑℜℨ", letter(U'\U0001D504', U'\U0001D51E'));
        case Font::sans:
            if (digit) return U'\U0001D7E2' + (code - U'0');
            return letter(U'\U0001D5A0', U'\U0001D5BA');
        case Font::monospace:
            if (digit) return U'\U0001D7F6' + (code - U'0');
            return letter(U'\U0001D670', U'\U0001D68A');
    }
    return code;
}

// A letter as a formula sets it: math italic (h is ℎ, U+210E); Greek lower case too; digits and the rest as they are.
char32_t italic(char32_t letter) noexcept {
    if (letter == U'h') return U'ℎ';
    if (letter >= U'a' && letter <= U'z') return U'\U0001D44E' + (letter - U'a');
    if (letter >= U'A' && letter <= U'Z') return U'\U0001D434' + (letter - U'A');
    if (letter >= U'α' && letter <= U'ω') return U'\U0001D6FC' + (letter - U'α');
    switch (letter) {
        case U'ϵ': return U'\U0001D716';
        case U'ϑ': return U'\U0001D717';
        case U'ϰ': return U'\U0001D718';
        case U'ϕ': return U'\U0001D719';
        case U'ϱ': return U'\U0001D71A';
        case U'ϖ': return U'\U0001D71B';
        case U'∂': return U'\U0001D715';
        default: return letter;
    }
}

AtomClass class_of(char32_t code) noexcept {
    switch (code) {
        case U'+': case U'-': case U'*': return AtomClass::bin;
        case U'=': case U'<': case U'>': case U':': return AtomClass::rel;
        case U'(': case U'[': return AtomClass::open;
        case U')': case U']': return AtomClass::close;
        case U',': case U';': return AtomClass::punct;
        case U'/': case U'|': case U'.': case U'!': case U'?': return code == U'!' || code == U'?' ? AtomClass::close : AtomClass::ord;
        default: return tables::class_of_code(code).value_or(AtomClass::ord);
    }
}

}  // namespace mlibs::text::math::tables
