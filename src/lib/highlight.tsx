import React from 'react';
import type { GeneratedFile } from './templates';

interface Token {
  text: string;
  className: string;
}

function tokenizeLine(line: string, lang: GeneratedFile['language']): Token[] {
  const tokens: Token[] = [];

  if (lang === 'yaml' || lang === 'makefile' || lang === 'gitignore') {
    const trimmed = line.trimStart();
    if (trimmed.startsWith('#')) {
      return [{ text: line, className: 'text-[#6B7689]' }];
    }
  }

  if (lang === 'yaml') {
    const keyMatch = line.match(/^(\s*(?:-\s+)?)([A-Za-z0-9_.-]+)(:)(.*)$/);
    if (keyMatch) {
      const [, prefix, key, colon, rest] = keyMatch;
      if (prefix) tokens.push({ text: prefix, className: 'text-[#9BA5B7]' });
      tokens.push({ text: key, className: 'text-[#7CC4FA]' });
      tokens.push({ text: colon, className: 'text-[#6B7689]' });
      if (rest) {
        if (/^\s*["'].*["']\s*$/.test(rest)) {
          tokens.push({ text: rest, className: 'text-[#98C379]' });
        } else if (/^\s*(true|false|null)\s*$/.test(rest)) {
          tokens.push({ text: rest, className: 'text-[#E5C07B]' });
        } else if (/^\s*\d+\s*$/.test(rest)) {
          tokens.push({ text: rest, className: 'text-[#D19A66]' });
        } else {
          tokens.push({ text: rest, className: 'text-[#DCE1EA]' });
        }
      }
      return tokens;
    }
    if (/^\s*-\s+/.test(line)) {
      const m = line.match(/^(\s*-\s+)(.*)$/);
      if (m) {
        return [
          { text: m[1], className: 'text-[#E63946]' },
          { text: m[2], className: 'text-[#98C379]' },
        ];
      }
    }
    return [{ text: line, className: 'text-[#DCE1EA]' }];
  }

  if (lang === 'json') {
    const re = /("(?:\\.|[^"\\])*")(\s*:)?|\b(true|false|null)\b|\b(-?\d+)\b/g;
    let lastIndex = 0;
    let match: RegExpExecArray | null;
    while ((match = re.exec(line)) !== null) {
      if (match.index > lastIndex) {
        tokens.push({ text: line.slice(lastIndex, match.index), className: 'text-[#8B95A7]' });
      }
      if (match[1] !== undefined) {
        if (match[2] !== undefined) {
          tokens.push({ text: match[1], className: 'text-[#7CC4FA]' });
          tokens.push({ text: match[2], className: 'text-[#8B95A7]' });
        } else {
          tokens.push({ text: match[1], className: 'text-[#98C379]' });
        }
      } else if (match[3] !== undefined) {
        tokens.push({ text: match[3], className: 'text-[#E5C07B]' });
      } else if (match[4] !== undefined) {
        tokens.push({ text: match[4], className: 'text-[#D19A66]' });
      }
      lastIndex = re.lastIndex;
    }
    if (lastIndex < line.length) {
      tokens.push({ text: line.slice(lastIndex), className: 'text-[#8B95A7]' });
    }
    return tokens;
  }

  if (lang === 'makefile') {
    const targetMatch = line.match(/^([A-Za-z0-9_.$()/-]+)(\s*:\s*)(.*)$/);
    if (targetMatch && !line.startsWith('\t')) {
      return [
        { text: targetMatch[1], className: 'text-[#E5C07B]' },
        { text: targetMatch[2], className: 'text-[#8B95A7]' },
        { text: targetMatch[3], className: 'text-[#DCE1EA]' },
      ];
    }
    const assignMatch = line.match(/^([A-Za-z0-9_]+)(\s*(?::=|\?=|\+=|=))(.*)$/);
    if (assignMatch) {
      return [
        { text: assignMatch[1], className: 'text-[#7CC4FA]' },
        { text: assignMatch[2], className: 'text-[#E63946]' },
        { text: assignMatch[3], className: 'text-[#98C379]' },
      ];
    }
    if (/^\s*(ifeq|ifneq|else|endif|include|export)\b/.test(line)) {
      return [{ text: line, className: 'text-[#C678DD]' }];
    }
    return [{ text: line, className: 'text-[#DCE1EA]' }];
  }

  if (lang === 'cpp') {
    const trimmed = line.trimStart();
    if (trimmed.startsWith('//')) {
      return [{ text: line, className: 'text-[#6B7689]' }];
    }
    if (trimmed.startsWith('#')) {
      const m = line.match(/^(\s*#\w+)(.*)$/);
      if (m) {
        return [
          { text: m[1], className: 'text-[#C678DD]' },
          { text: m[2], className: 'text-[#98C379]' },
        ];
      }
    }
    const re =
      /(\/\/.*$)|("(?:\\.|[^"\\])*")|\b(int|bool|void|char|u8|u32|u64|s32|auto|const|constexpr|static|struct|enum|class|if|else|while|for|switch|case|break|return|true|false|nullptr|continue|pragma|once)\b|\b(\d+|0x[0-9a-fA-F]+)\b/g;
    let lastIndex = 0;
    let match: RegExpExecArray | null;
    while ((match = re.exec(line)) !== null) {
      if (match.index > lastIndex) {
        tokens.push({ text: line.slice(lastIndex, match.index), className: 'text-[#DCE1EA]' });
      }
      if (match[1] !== undefined) {
        tokens.push({ text: match[1], className: 'text-[#6B7689]' });
      } else if (match[2] !== undefined) {
        tokens.push({ text: match[2], className: 'text-[#98C379]' });
      } else if (match[3] !== undefined) {
        tokens.push({ text: match[3], className: 'text-[#C678DD]' });
      } else if (match[4] !== undefined) {
        tokens.push({ text: match[4], className: 'text-[#D19A66]' });
      }
      lastIndex = re.lastIndex;
    }
    if (lastIndex < line.length) {
      tokens.push({ text: line.slice(lastIndex), className: 'text-[#DCE1EA]' });
    }
    return tokens;
  }

  if (lang === 'markdown') {
    if (line.startsWith('#')) {
      return [{ text: line, className: 'text-[#7CC4FA] font-semibold' }];
    }
    return [{ text: line, className: 'text-[#DCE1EA]' }];
  }

  return [{ text: line, className: 'text-[#DCE1EA]' }];
}

export function CodeViewer({ file }: { file: GeneratedFile }) {
  const lines = file.content.split('\n');
  // Avoid trailing blank phantom line
  const displayLines = lines[lines.length - 1] === '' ? lines.slice(0, -1) : lines;

  return (
    <div className="code-scroll overflow-auto h-full bg-[#0C0E12] font-mono text-[13px] leading-[1.65]">
      <table className="w-full border-collapse">
        <tbody>
          {displayLines.map((line, index) => {
            const tokens = tokenizeLine(line, file.language);
            return (
              <tr key={index} className="hover:bg-[#141821]">
                <td className="w-12 select-none px-4 py-0 text-right align-top text-[#4B5568] tabular-nums">
                  {index + 1}
                </td>
                <td className="whitespace-pre pr-6 py-0">
                  {tokens.map((tok, i) => (
                    <span key={i} className={tok.className}>
                      {tok.text}
                    </span>
                  ))}
                  {line === '' ? ' ' : null}
                </td>
              </tr>
            );
          })}
        </tbody>
      </table>
    </div>
  );
}
