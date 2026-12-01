.text
.globl kernel_enter
kernel_enter:
    cli
    cld
    # Microsoft x64 ABI: RCX=CR3, RDX=stack top, R8=BootInfo
    movq %rcx, %cr3
    movq %rdx, %rsp
    andq $-16, %rsp
    subq $32, %rsp
    movq %r8, %rcx
    call kernel_main
1:  pause
    jmp 1b

# 独自 GDT/IDT をロードし、far return で CS を再設定する。
.globl install_tables
install_tables:
    lgdt (%rcx)
    lidt (%rdx)
    pushq $8
    leaq 2f(%rip), %rax
    pushq %rax
    lretq
2:  movw $16, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    ret
.globl test_ud, ud_fault, ud_resume, test_bp, bp_resume
test_ud:
ud_fault:
    ud2
ud_resume:
    ret
test_bp:
    int3
bp_resume:
    ret
# 全 GPR と FXSAVE 領域を保存し、Microsoft x64 ABI で C を呼ぶ。
exception_common:
    cld
    pushq %rax
    pushq %rcx
    pushq %rdx
    pushq %rbx
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, %rbx
    leaq 120(%rbx), %rcx
    andq $-16, %rsp
    subq $544, %rsp
    fxsave64 32(%rsp)
    call exception_dispatch
    fxrstor64 32(%rsp)
    movq %rbx, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rdi
    popq %rsi
    popq %rbp
    popq %rbx
    popq %rdx
    popq %rcx
    popq %rax
    addq $16, %rsp
    iretq
exception_0:
    pushq $0
    pushq $0
    jmp exception_common
exception_1:
    pushq $0
    pushq $1
    jmp exception_common
exception_2:
    pushq $0
    pushq $2
    jmp exception_common
exception_3:
    pushq $0
    pushq $3
    jmp exception_common
exception_4:
    pushq $0
    pushq $4
    jmp exception_common
exception_5:
    pushq $0
    pushq $5
    jmp exception_common
exception_6:
    pushq $0
    pushq $6
    jmp exception_common
exception_7:
    pushq $0
    pushq $7
    jmp exception_common
exception_8:
    pushq $8
    jmp exception_common
exception_9:
    pushq $0
    pushq $9
    jmp exception_common
exception_10:
    pushq $10
    jmp exception_common
exception_11:
    pushq $11
    jmp exception_common
exception_12:
    pushq $12
    jmp exception_common
exception_13:
    pushq $13
    jmp exception_common
exception_14:
    pushq $14
    jmp exception_common
exception_15:
    pushq $0
    pushq $15
    jmp exception_common
exception_16:
    pushq $0
    pushq $16
    jmp exception_common
exception_17:
    pushq $17
    jmp exception_common
exception_18:
    pushq $0
    pushq $18
    jmp exception_common
exception_19:
    pushq $0
    pushq $19
    jmp exception_common
exception_20:
    pushq $0
    pushq $20
    jmp exception_common
exception_21:
    pushq $21
    jmp exception_common
exception_22:
    pushq $0
    pushq $22
    jmp exception_common
exception_23:
    pushq $0
    pushq $23
    jmp exception_common
exception_24:
    pushq $0
    pushq $24
    jmp exception_common
exception_25:
    pushq $0
    pushq $25
    jmp exception_common
exception_26:
    pushq $0
    pushq $26
    jmp exception_common
exception_27:
    pushq $0
    pushq $27
    jmp exception_common
exception_28:
    pushq $0
    pushq $28
    jmp exception_common
exception_29:
    pushq $29
    jmp exception_common
exception_30:
    pushq $30
    jmp exception_common
exception_31:
    pushq $0
    pushq $31
    jmp exception_common
exception_32:
    pushq $0
    pushq $32
    jmp exception_common
exception_33:
    pushq $0
    pushq $33
    jmp exception_common
exception_34:
    pushq $0
    pushq $34
    jmp exception_common
exception_35:
    pushq $0
    pushq $35
    jmp exception_common
exception_36:
    pushq $0
    pushq $36
    jmp exception_common
exception_37:
    pushq $0
    pushq $37
    jmp exception_common
exception_38:
    pushq $0
    pushq $38
    jmp exception_common
exception_39:
    pushq $0
    pushq $39
    jmp exception_common
exception_40:
    pushq $0
    pushq $40
    jmp exception_common
exception_41:
    pushq $0
    pushq $41
    jmp exception_common
exception_42:
    pushq $0
    pushq $42
    jmp exception_common
exception_43:
    pushq $0
    pushq $43
    jmp exception_common
exception_44:
    pushq $0
    pushq $44
    jmp exception_common
exception_45:
    pushq $0
    pushq $45
    jmp exception_common
exception_46:
    pushq $0
    pushq $46
    jmp exception_common
exception_47:
    pushq $0
    pushq $47
    jmp exception_common
exception_48:
    pushq $0
    pushq $48
    jmp exception_common
exception_49:
    pushq $0
    pushq $49
    jmp exception_common
exception_50:
    pushq $0
    pushq $50
    jmp exception_common
exception_51:
    pushq $0
    pushq $51
    jmp exception_common
exception_52:
    pushq $0
    pushq $52
    jmp exception_common
exception_53:
    pushq $0
    pushq $53
    jmp exception_common
exception_54:
    pushq $0
    pushq $54
    jmp exception_common
exception_55:
    pushq $0
    pushq $55
    jmp exception_common
exception_56:
    pushq $0
    pushq $56
    jmp exception_common
exception_57:
    pushq $0
    pushq $57
    jmp exception_common
exception_58:
    pushq $0
    pushq $58
    jmp exception_common
exception_59:
    pushq $0
    pushq $59
    jmp exception_common
exception_60:
    pushq $0
    pushq $60
    jmp exception_common
exception_61:
    pushq $0
    pushq $61
    jmp exception_common
exception_62:
    pushq $0
    pushq $62
    jmp exception_common
exception_63:
    pushq $0
    pushq $63
    jmp exception_common
exception_64:
    pushq $0
    pushq $64
    jmp exception_common
exception_65:
    pushq $0
    pushq $65
    jmp exception_common
exception_66:
    pushq $0
    pushq $66
    jmp exception_common
exception_67:
    pushq $0
    pushq $67
    jmp exception_common
exception_68:
    pushq $0
    pushq $68
    jmp exception_common
exception_69:
    pushq $0
    pushq $69
    jmp exception_common
exception_70:
    pushq $0
    pushq $70
    jmp exception_common
exception_71:
    pushq $0
    pushq $71
    jmp exception_common
exception_72:
    pushq $0
    pushq $72
    jmp exception_common
exception_73:
    pushq $0
    pushq $73
    jmp exception_common
exception_74:
    pushq $0
    pushq $74
    jmp exception_common
exception_75:
    pushq $0
    pushq $75
    jmp exception_common
exception_76:
    pushq $0
    pushq $76
    jmp exception_common
exception_77:
    pushq $0
    pushq $77
    jmp exception_common
exception_78:
    pushq $0
    pushq $78
    jmp exception_common
exception_79:
    pushq $0
    pushq $79
    jmp exception_common
exception_80:
    pushq $0
    pushq $80
    jmp exception_common
exception_81:
    pushq $0
    pushq $81
    jmp exception_common
exception_82:
    pushq $0
    pushq $82
    jmp exception_common
exception_83:
    pushq $0
    pushq $83
    jmp exception_common
exception_84:
    pushq $0
    pushq $84
    jmp exception_common
exception_85:
    pushq $0
    pushq $85
    jmp exception_common
exception_86:
    pushq $0
    pushq $86
    jmp exception_common
exception_87:
    pushq $0
    pushq $87
    jmp exception_common
exception_88:
    pushq $0
    pushq $88
    jmp exception_common
exception_89:
    pushq $0
    pushq $89
    jmp exception_common
exception_90:
    pushq $0
    pushq $90
    jmp exception_common
exception_91:
    pushq $0
    pushq $91
    jmp exception_common
exception_92:
    pushq $0
    pushq $92
    jmp exception_common
exception_93:
    pushq $0
    pushq $93
    jmp exception_common
exception_94:
    pushq $0
    pushq $94
    jmp exception_common
exception_95:
    pushq $0
    pushq $95
    jmp exception_common
exception_96:
    pushq $0
    pushq $96
    jmp exception_common
exception_97:
    pushq $0
    pushq $97
    jmp exception_common
exception_98:
    pushq $0
    pushq $98
    jmp exception_common
exception_99:
    pushq $0
    pushq $99
    jmp exception_common
exception_100:
    pushq $0
    pushq $100
    jmp exception_common
exception_101:
    pushq $0
    pushq $101
    jmp exception_common
exception_102:
    pushq $0
    pushq $102
    jmp exception_common
exception_103:
    pushq $0
    pushq $103
    jmp exception_common
exception_104:
    pushq $0
    pushq $104
    jmp exception_common
exception_105:
    pushq $0
    pushq $105
    jmp exception_common
exception_106:
    pushq $0
    pushq $106
    jmp exception_common
exception_107:
    pushq $0
    pushq $107
    jmp exception_common
exception_108:
    pushq $0
    pushq $108
    jmp exception_common
exception_109:
    pushq $0
    pushq $109
    jmp exception_common
exception_110:
    pushq $0
    pushq $110
    jmp exception_common
exception_111:
    pushq $0
    pushq $111
    jmp exception_common
exception_112:
    pushq $0
    pushq $112
    jmp exception_common
exception_113:
    pushq $0
    pushq $113
    jmp exception_common
exception_114:
    pushq $0
    pushq $114
    jmp exception_common
exception_115:
    pushq $0
    pushq $115
    jmp exception_common
exception_116:
    pushq $0
    pushq $116
    jmp exception_common
exception_117:
    pushq $0
    pushq $117
    jmp exception_common
exception_118:
    pushq $0
    pushq $118
    jmp exception_common
exception_119:
    pushq $0
    pushq $119
    jmp exception_common
exception_120:
    pushq $0
    pushq $120
    jmp exception_common
exception_121:
    pushq $0
    pushq $121
    jmp exception_common
exception_122:
    pushq $0
    pushq $122
    jmp exception_common
exception_123:
    pushq $0
    pushq $123
    jmp exception_common
exception_124:
    pushq $0
    pushq $124
    jmp exception_common
exception_125:
    pushq $0
    pushq $125
    jmp exception_common
exception_126:
    pushq $0
    pushq $126
    jmp exception_common
exception_127:
    pushq $0
    pushq $127
    jmp exception_common
exception_128:
    pushq $0
    pushq $128
    jmp exception_common
exception_129:
    pushq $0
    pushq $129
    jmp exception_common
exception_130:
    pushq $0
    pushq $130
    jmp exception_common
exception_131:
    pushq $0
    pushq $131
    jmp exception_common
exception_132:
    pushq $0
    pushq $132
    jmp exception_common
exception_133:
    pushq $0
    pushq $133
    jmp exception_common
exception_134:
    pushq $0
    pushq $134
    jmp exception_common
exception_135:
    pushq $0
    pushq $135
    jmp exception_common
exception_136:
    pushq $0
    pushq $136
    jmp exception_common
exception_137:
    pushq $0
    pushq $137
    jmp exception_common
exception_138:
    pushq $0
    pushq $138
    jmp exception_common
exception_139:
    pushq $0
    pushq $139
    jmp exception_common
exception_140:
    pushq $0
    pushq $140
    jmp exception_common
exception_141:
    pushq $0
    pushq $141
    jmp exception_common
exception_142:
    pushq $0
    pushq $142
    jmp exception_common
exception_143:
    pushq $0
    pushq $143
    jmp exception_common
exception_144:
    pushq $0
    pushq $144
    jmp exception_common
exception_145:
    pushq $0
    pushq $145
    jmp exception_common
exception_146:
    pushq $0
    pushq $146
    jmp exception_common
exception_147:
    pushq $0
    pushq $147
    jmp exception_common
exception_148:
    pushq $0
    pushq $148
    jmp exception_common
exception_149:
    pushq $0
    pushq $149
    jmp exception_common
exception_150:
    pushq $0
    pushq $150
    jmp exception_common
exception_151:
    pushq $0
    pushq $151
    jmp exception_common
exception_152:
    pushq $0
    pushq $152
    jmp exception_common
exception_153:
    pushq $0
    pushq $153
    jmp exception_common
exception_154:
    pushq $0
    pushq $154
    jmp exception_common
exception_155:
    pushq $0
    pushq $155
    jmp exception_common
exception_156:
    pushq $0
    pushq $156
    jmp exception_common
exception_157:
    pushq $0
    pushq $157
    jmp exception_common
exception_158:
    pushq $0
    pushq $158
    jmp exception_common
exception_159:
    pushq $0
    pushq $159
    jmp exception_common
exception_160:
    pushq $0
    pushq $160
    jmp exception_common
exception_161:
    pushq $0
    pushq $161
    jmp exception_common
exception_162:
    pushq $0
    pushq $162
    jmp exception_common
exception_163:
    pushq $0
    pushq $163
    jmp exception_common
exception_164:
    pushq $0
    pushq $164
    jmp exception_common
exception_165:
    pushq $0
    pushq $165
    jmp exception_common
exception_166:
    pushq $0
    pushq $166
    jmp exception_common
exception_167:
    pushq $0
    pushq $167
    jmp exception_common
exception_168:
    pushq $0
    pushq $168
    jmp exception_common
exception_169:
    pushq $0
    pushq $169
    jmp exception_common
exception_170:
    pushq $0
    pushq $170
    jmp exception_common
exception_171:
    pushq $0
    pushq $171
    jmp exception_common
exception_172:
    pushq $0
    pushq $172
    jmp exception_common
exception_173:
    pushq $0
    pushq $173
    jmp exception_common
exception_174:
    pushq $0
    pushq $174
    jmp exception_common
exception_175:
    pushq $0
    pushq $175
    jmp exception_common
exception_176:
    pushq $0
    pushq $176
    jmp exception_common
exception_177:
    pushq $0
    pushq $177
    jmp exception_common
exception_178:
    pushq $0
    pushq $178
    jmp exception_common
exception_179:
    pushq $0
    pushq $179
    jmp exception_common
exception_180:
    pushq $0
    pushq $180
    jmp exception_common
exception_181:
    pushq $0
    pushq $181
    jmp exception_common
exception_182:
    pushq $0
    pushq $182
    jmp exception_common
exception_183:
    pushq $0
    pushq $183
    jmp exception_common
exception_184:
    pushq $0
    pushq $184
    jmp exception_common
exception_185:
    pushq $0
    pushq $185
    jmp exception_common
exception_186:
    pushq $0
    pushq $186
    jmp exception_common
exception_187:
    pushq $0
    pushq $187
    jmp exception_common
exception_188:
    pushq $0
    pushq $188
    jmp exception_common
exception_189:
    pushq $0
    pushq $189
    jmp exception_common
exception_190:
    pushq $0
    pushq $190
    jmp exception_common
exception_191:
    pushq $0
    pushq $191
    jmp exception_common
exception_192:
    pushq $0
    pushq $192
    jmp exception_common
exception_193:
    pushq $0
    pushq $193
    jmp exception_common
exception_194:
    pushq $0
    pushq $194
    jmp exception_common
exception_195:
    pushq $0
    pushq $195
    jmp exception_common
exception_196:
    pushq $0
    pushq $196
    jmp exception_common
exception_197:
    pushq $0
    pushq $197
    jmp exception_common
exception_198:
    pushq $0
    pushq $198
    jmp exception_common
exception_199:
    pushq $0
    pushq $199
    jmp exception_common
exception_200:
    pushq $0
    pushq $200
    jmp exception_common
exception_201:
    pushq $0
    pushq $201
    jmp exception_common
exception_202:
    pushq $0
    pushq $202
    jmp exception_common
exception_203:
    pushq $0
    pushq $203
    jmp exception_common
exception_204:
    pushq $0
    pushq $204
    jmp exception_common
exception_205:
    pushq $0
    pushq $205
    jmp exception_common
exception_206:
    pushq $0
    pushq $206
    jmp exception_common
exception_207:
    pushq $0
    pushq $207
    jmp exception_common
exception_208:
    pushq $0
    pushq $208
    jmp exception_common
exception_209:
    pushq $0
    pushq $209
    jmp exception_common
exception_210:
    pushq $0
    pushq $210
    jmp exception_common
exception_211:
    pushq $0
    pushq $211
    jmp exception_common
exception_212:
    pushq $0
    pushq $212
    jmp exception_common
exception_213:
    pushq $0
    pushq $213
    jmp exception_common
exception_214:
    pushq $0
    pushq $214
    jmp exception_common
exception_215:
    pushq $0
    pushq $215
    jmp exception_common
exception_216:
    pushq $0
    pushq $216
    jmp exception_common
exception_217:
    pushq $0
    pushq $217
    jmp exception_common
exception_218:
    pushq $0
    pushq $218
    jmp exception_common
exception_219:
    pushq $0
    pushq $219
    jmp exception_common
exception_220:
    pushq $0
    pushq $220
    jmp exception_common
exception_221:
    pushq $0
    pushq $221
    jmp exception_common
exception_222:
    pushq $0
    pushq $222
    jmp exception_common
exception_223:
    pushq $0
    pushq $223
    jmp exception_common
exception_224:
    pushq $0
    pushq $224
    jmp exception_common
exception_225:
    pushq $0
    pushq $225
    jmp exception_common
exception_226:
    pushq $0
    pushq $226
    jmp exception_common
exception_227:
    pushq $0
    pushq $227
    jmp exception_common
exception_228:
    pushq $0
    pushq $228
    jmp exception_common
exception_229:
    pushq $0
    pushq $229
    jmp exception_common
exception_230:
    pushq $0
    pushq $230
    jmp exception_common
exception_231:
    pushq $0
    pushq $231
    jmp exception_common
exception_232:
    pushq $0
    pushq $232
    jmp exception_common
exception_233:
    pushq $0
    pushq $233
    jmp exception_common
exception_234:
    pushq $0
    pushq $234
    jmp exception_common
exception_235:
    pushq $0
    pushq $235
    jmp exception_common
exception_236:
    pushq $0
    pushq $236
    jmp exception_common
exception_237:
    pushq $0
    pushq $237
    jmp exception_common
exception_238:
    pushq $0
    pushq $238
    jmp exception_common
exception_239:
    pushq $0
    pushq $239
    jmp exception_common
exception_240:
    pushq $0
    pushq $240
    jmp exception_common
exception_241:
    pushq $0
    pushq $241
    jmp exception_common
exception_242:
    pushq $0
    pushq $242
    jmp exception_common
exception_243:
    pushq $0
    pushq $243
    jmp exception_common
exception_244:
    pushq $0
    pushq $244
    jmp exception_common
exception_245:
    pushq $0
    pushq $245
    jmp exception_common
exception_246:
    pushq $0
    pushq $246
    jmp exception_common
exception_247:
    pushq $0
    pushq $247
    jmp exception_common
exception_248:
    pushq $0
    pushq $248
    jmp exception_common
exception_249:
    pushq $0
    pushq $249
    jmp exception_common
exception_250:
    pushq $0
    pushq $250
    jmp exception_common
exception_251:
    pushq $0
    pushq $251
    jmp exception_common
exception_252:
    pushq $0
    pushq $252
    jmp exception_common
exception_253:
    pushq $0
    pushq $253
    jmp exception_common
exception_254:
    pushq $0
    pushq $254
    jmp exception_common
exception_255:
    pushq $0
    pushq $255
    jmp exception_common

.data
.p2align 3
.globl exception_vectors
exception_vectors:
    .quad exception_0
    .quad exception_1
    .quad exception_2
    .quad exception_3
    .quad exception_4
    .quad exception_5
    .quad exception_6
    .quad exception_7
    .quad exception_8
    .quad exception_9
    .quad exception_10
    .quad exception_11
    .quad exception_12
    .quad exception_13
    .quad exception_14
    .quad exception_15
    .quad exception_16
    .quad exception_17
    .quad exception_18
    .quad exception_19
    .quad exception_20
    .quad exception_21
    .quad exception_22
    .quad exception_23
    .quad exception_24
    .quad exception_25
    .quad exception_26
    .quad exception_27
    .quad exception_28
    .quad exception_29
    .quad exception_30
    .quad exception_31
    .quad exception_32
    .quad exception_33
    .quad exception_34
    .quad exception_35
    .quad exception_36
    .quad exception_37
    .quad exception_38
    .quad exception_39
    .quad exception_40
    .quad exception_41
    .quad exception_42
    .quad exception_43
    .quad exception_44
    .quad exception_45
    .quad exception_46
    .quad exception_47
    .quad exception_48
    .quad exception_49
    .quad exception_50
    .quad exception_51
    .quad exception_52
    .quad exception_53
    .quad exception_54
    .quad exception_55
    .quad exception_56
    .quad exception_57
    .quad exception_58
    .quad exception_59
    .quad exception_60
    .quad exception_61
    .quad exception_62
    .quad exception_63
    .quad exception_64
    .quad exception_65
    .quad exception_66
    .quad exception_67
    .quad exception_68
    .quad exception_69
    .quad exception_70
    .quad exception_71
    .quad exception_72
    .quad exception_73
    .quad exception_74
    .quad exception_75
    .quad exception_76
    .quad exception_77
    .quad exception_78
    .quad exception_79
    .quad exception_80
    .quad exception_81
    .quad exception_82
    .quad exception_83
    .quad exception_84
    .quad exception_85
    .quad exception_86
    .quad exception_87
    .quad exception_88
    .quad exception_89
    .quad exception_90
    .quad exception_91
    .quad exception_92
    .quad exception_93
    .quad exception_94
    .quad exception_95
    .quad exception_96
    .quad exception_97
    .quad exception_98
    .quad exception_99
    .quad exception_100
    .quad exception_101
    .quad exception_102
    .quad exception_103
    .quad exception_104
    .quad exception_105
    .quad exception_106
    .quad exception_107
    .quad exception_108
    .quad exception_109
    .quad exception_110
    .quad exception_111
    .quad exception_112
    .quad exception_113
    .quad exception_114
    .quad exception_115
    .quad exception_116
    .quad exception_117
    .quad exception_118
    .quad exception_119
    .quad exception_120
    .quad exception_121
    .quad exception_122
    .quad exception_123
    .quad exception_124
    .quad exception_125
    .quad exception_126
    .quad exception_127
    .quad exception_128
    .quad exception_129
    .quad exception_130
    .quad exception_131
    .quad exception_132
    .quad exception_133
    .quad exception_134
    .quad exception_135
    .quad exception_136
    .quad exception_137
    .quad exception_138
    .quad exception_139
    .quad exception_140
    .quad exception_141
    .quad exception_142
    .quad exception_143
    .quad exception_144
    .quad exception_145
    .quad exception_146
    .quad exception_147
    .quad exception_148
    .quad exception_149
    .quad exception_150
    .quad exception_151
    .quad exception_152
    .quad exception_153
    .quad exception_154
    .quad exception_155
    .quad exception_156
    .quad exception_157
    .quad exception_158
    .quad exception_159
    .quad exception_160
    .quad exception_161
    .quad exception_162
    .quad exception_163
    .quad exception_164
    .quad exception_165
    .quad exception_166
    .quad exception_167
    .quad exception_168
    .quad exception_169
    .quad exception_170
    .quad exception_171
    .quad exception_172
    .quad exception_173
    .quad exception_174
    .quad exception_175
    .quad exception_176
    .quad exception_177
    .quad exception_178
    .quad exception_179
    .quad exception_180
    .quad exception_181
    .quad exception_182
    .quad exception_183
    .quad exception_184
    .quad exception_185
    .quad exception_186
    .quad exception_187
    .quad exception_188
    .quad exception_189
    .quad exception_190
    .quad exception_191
    .quad exception_192
    .quad exception_193
    .quad exception_194
    .quad exception_195
    .quad exception_196
    .quad exception_197
    .quad exception_198
    .quad exception_199
    .quad exception_200
    .quad exception_201
    .quad exception_202
    .quad exception_203
    .quad exception_204
    .quad exception_205
    .quad exception_206
    .quad exception_207
    .quad exception_208
    .quad exception_209
    .quad exception_210
    .quad exception_211
    .quad exception_212
    .quad exception_213
    .quad exception_214
    .quad exception_215
    .quad exception_216
    .quad exception_217
    .quad exception_218
    .quad exception_219
    .quad exception_220
    .quad exception_221
    .quad exception_222
    .quad exception_223
    .quad exception_224
    .quad exception_225
    .quad exception_226
    .quad exception_227
    .quad exception_228
    .quad exception_229
    .quad exception_230
    .quad exception_231
    .quad exception_232
    .quad exception_233
    .quad exception_234
    .quad exception_235
    .quad exception_236
    .quad exception_237
    .quad exception_238
    .quad exception_239
    .quad exception_240
    .quad exception_241
    .quad exception_242
    .quad exception_243
    .quad exception_244
    .quad exception_245
    .quad exception_246
    .quad exception_247
    .quad exception_248
    .quad exception_249
    .quad exception_250
    .quad exception_251
    .quad exception_252
    .quad exception_253
    .quad exception_254
    .quad exception_255
