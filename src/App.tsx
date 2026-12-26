/**
 * @license
 * SPDX-License-Identifier: Apache-2.0
 */

import { useMemo, useState } from 'react';
import JSZip from 'jszip';
import {
  Check,
  Copy,
  Download,
  FileCode2,
  FileJson,
  FileText,
  FolderGit2,
  Workflow,
} from 'lucide-react';
import {
  DEFAULT_CONFIG,
  generateFiles,
  type GeneratedFile,
  type ToolchainConfig,
} from './lib/templates';
import { CodeViewer } from './lib/highlight';
import { ConfigView } from './components/ConfigView';
import { GuideView } from './components/GuideView';

type ActiveTab = 'files' | 'config' | 'guide';

function fileIcon(file: GeneratedFile) {
  if (file.category === 'ci') return <Workflow className="h-4 w-4 shrink-0 text-[#7CC4FA]" />;
  if (file.language === 'json') return <FileJson className="h-4 w-4 shrink-0 text-[#E5C07B]" />;
  if (file.language === 'cpp') return <FileCode2 className="h-4 w-4 shrink-0 text-[#98C379]" />;
  return <FileText className="h-4 w-4 shrink-0 text-[#8F9AB0]" />;
}

function downloadBlob(blob: Blob, filename: string) {
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  document.body.removeChild(a);
  URL.revokeObjectURL(url);
}

const CATEGORY_LABELS: Array<{ id: GeneratedFile['category']; label: string }> = [
  { id: 'ci', label: 'GitHub Actions' },
  { id: 'build', label: 'Build' },
  { id: 'config', label: 'Metadados NPDM' },
  { id: 'source', label: 'Código C++17' },
  { id: 'docs', label: 'Documentação' },
];

export default function App() {
  const [config, setConfig] = useState<ToolchainConfig>(DEFAULT_CONFIG);
  const [activeTab, setActiveTab] = useState<ActiveTab>('files');
  const [selectedPath, setSelectedPath] = useState<string>('.github/workflows/build.yml');
  const [copiedPath, setCopiedPath] = useState<string | null>(null);
  const [isZipping, setIsZipping] = useState(false);

  const files = useMemo(() => generateFiles(config), [config]);

  const activeFile = useMemo(() => {
    return files.find((f) => f.path === selectedPath) ?? files[0];
  }, [files, selectedPath]);

  const activeLineCount = useMemo(() => {
    const raw = activeFile.content.split('\n');
    return raw[raw.length - 1] === '' ? raw.length - 1 : raw.length;
  }, [activeFile]);

  const handleCopyFile = async (file: GeneratedFile) => {
    try {
      await navigator.clipboard.writeText(file.content);
      setCopiedPath(file.path);
      window.setTimeout(() => setCopiedPath((curr) => (curr === file.path ? null : curr)), 1800);
    } catch {
      const textarea = document.createElement('textarea');
      textarea.value = file.content;
      textarea.style.position = 'fixed';
      textarea.style.opacity = '0';
      document.body.appendChild(textarea);
      textarea.select();
      document.execCommand('copy');
      document.body.removeChild(textarea);
      setCopiedPath(file.path);
      window.setTimeout(() => setCopiedPath((curr) => (curr === file.path ? null : curr)), 1800);
    }
  };

  const handleDownloadSingle = (file: GeneratedFile) => {
    const baseName = file.path.split('/').pop() ?? 'file.txt';
    const blob = new Blob([file.content], { type: 'text/plain;charset=utf-8' });
    downloadBlob(blob, baseName);
  };

  const handleDownloadZip = async () => {
    setIsZipping(true);
    try {
      const zip = new JSZip();
      for (const file of files) {
        zip.file(file.path, file.content);
      }
      const blob = await zip.generateAsync({ type: 'blob' });
      const target = config.projectName.trim().replace(/[^a-zA-Z0-9_-]/g, '') || 'SwitchLauncher';
      downloadBlob(blob, `${target}-github-repo.zip`);
    } finally {
      setIsZipping(false);
    }
  };

  return (
    <div className="flex min-h-screen flex-col bg-[#0C0E12] text-[#E6E9EF]">
      {/* Top Bar Contract: Wordmark — 3 concise nav links — 1 primary CTA */}
      <header className="sticky top-0 z-20 flex h-16 items-center justify-between gap-8 border-b border-[#202632] bg-[#0F1218]/95 px-6 backdrop-blur-sm">
        <button
          type="button"
          onClick={() => setActiveTab('files')}
          className="whitespace-nowrap shrink-0 text-left text-base font-semibold tracking-tight text-[#F1F5F9] focus-visible:outline-2 focus-visible:outline-offset-4 focus-visible:outline-[#E63946]"
        >
          SwitchLauncher
        </button>

        <nav className="flex items-center gap-6" aria-label="Seções principais">
          {(
            [
              { id: 'files', label: 'Arquivos' },
              { id: 'config', label: 'Configuração' },
              { id: 'guide', label: 'Como baixar' },
            ] as const
          ).map((item) => {
            const active = activeTab === item.id;
            return (
              <button
                key={item.id}
                type="button"
                onClick={() => setActiveTab(item.id)}
                className={`whitespace-nowrap shrink-0 border-b-2 py-5 text-sm font-medium transition-colors focus-visible:outline-none ${
                  active
                    ? 'border-[#E63946] text-[#F1F5F9]'
                    : 'border-transparent text-[#8F9AB0] hover:text-[#E6E9EF]'
                }`}
              >
                {item.label}
              </button>
            );
          })}
        </nav>

        <div className="shrink-0">
          <button
            type="button"
            disabled={isZipping}
            onClick={handleDownloadZip}
            className="inline-flex items-center gap-2 whitespace-nowrap shrink-0 rounded-md bg-[#E63946] px-4 py-2 text-xs font-semibold text-white transition-colors hover:bg-[#D62839] disabled:opacity-60 focus-visible:outline-2 focus-visible:outline-offset-2 focus-visible:outline-[#E63946]"
          >
            <Download className="h-3.5 w-3.5" />
            {isZipping ? 'Gerando .zip...' : 'Baixar .zip'}
          </button>
        </div>
      </header>

      {activeTab === 'files' && (
        <main className="flex flex-1 flex-col lg:flex-row lg:overflow-hidden lg:h-[calc(100vh-4rem)]">
          {/* Sidebar repository tree */}
          <aside className="w-full shrink-0 border-b border-[#202632] bg-[#12161D] lg:w-80 lg:overflow-y-auto lg:border-r lg:border-b-0">
            <div className="flex items-center justify-between border-b border-[#202632] px-5 py-3.5">
              <div className="flex items-center gap-2 text-xs font-medium text-[#CBD5E1]">
                <FolderGit2 className="h-4 w-4 text-[#8F9AB0]" />
                <span>Estrutura do repositório</span>
              </div>
              <span className="font-mono text-xs text-[#6B7689] tabular-nums">
                {files.length} arquivos
              </span>
            </div>

            <div className="py-3">
              {CATEGORY_LABELS.map((cat) => {
                const group = files.filter((f) => f.category === cat.id);
                if (group.length === 0) return null;
                return (
                  <div key={cat.id} className="mb-3 last:mb-0">
                    <div className="px-5 py-1.5 text-[11px] font-medium text-[#6B7689]">
                      {cat.label}
                    </div>
                    <div className="space-y-0.5 px-2">
                      {group.map((file) => {
                        const selected = file.path === activeFile.path;
                        return (
                          <button
                            key={file.path}
                            type="button"
                            onClick={() => setSelectedPath(file.path)}
                            className={`flex w-full items-center gap-2.5 rounded-md px-3 py-2 text-left transition-colors focus-visible:outline-2 focus-visible:outline-[#E63946] ${
                              selected
                                ? 'bg-[#1D2432] text-[#F1F5F9]'
                                : 'text-[#9BA5B7] hover:bg-[#171C26] hover:text-[#E6E9EF]'
                            }`}
                          >
                            {fileIcon(file)}
                            <span className="truncate font-mono text-xs">{file.path}</span>
                          </button>
                        );
                      })}
                    </div>
                  </div>
                );
              })}
            </div>
          </aside>

          {/* Code editor viewport */}
          <section className="flex min-w-0 flex-1 flex-col bg-[#0C0E12]">
            <div className="flex flex-wrap items-center justify-between gap-4 border-b border-[#202632] bg-[#10141B] px-5 py-3">
              <div className="min-w-0">
                <div className="flex items-center gap-2">
                  {fileIcon(activeFile)}
                  <span className="truncate font-mono text-sm font-medium text-[#F1F5F9]">
                    {activeFile.path}
                  </span>
                </div>
                <div className="mt-1 flex flex-wrap items-center gap-2 text-xs text-[#7D889D]">
                  <span>{activeFile.summary}</span>
                  <span aria-hidden="true">·</span>
                  <span className="font-mono tabular-nums">{activeLineCount} linhas</span>
                </div>
              </div>

              <div className="flex items-center gap-2 shrink-0">
                <button
                  type="button"
                  onClick={() => handleCopyFile(activeFile)}
                  className="inline-flex items-center gap-1.5 whitespace-nowrap shrink-0 rounded-md border border-[#283040] bg-[#141922] px-3 py-1.5 text-xs font-medium text-[#CBD5E1] transition-colors hover:border-[#3A4559] hover:text-white focus-visible:outline-2 focus-visible:outline-[#E63946]"
                >
                  {copiedPath === activeFile.path ? (
                    <>
                      <Check className="h-3.5 w-3.5 text-[#16A34A]" />
                      Copiado
                    </>
                  ) : (
                    <>
                      <Copy className="h-3.5 w-3.5" />
                      Copiar
                    </>
                  )}
                </button>
                <button
                  type="button"
                  onClick={() => handleDownloadSingle(activeFile)}
                  className="inline-flex items-center gap-1.5 whitespace-nowrap shrink-0 rounded-md border border-[#283040] bg-[#141922] px-3 py-1.5 text-xs font-medium text-[#CBD5E1] transition-colors hover:border-[#3A4559] hover:text-white focus-visible:outline-2 focus-visible:outline-[#E63946]"
                >
                  <Download className="h-3.5 w-3.5" />
                  Baixar
                </button>
              </div>
            </div>

            <div className="min-h-[420px] flex-1 overflow-hidden">
              <CodeViewer file={activeFile} />
            </div>
          </section>
        </main>
      )}

      {activeTab === 'config' && (
        <main className="flex-1 bg-[#0C0E12]">
          <ConfigView
            config={config}
            onChange={setConfig}
            onReset={() => setConfig(DEFAULT_CONFIG)}
          />
        </main>
      )}

      {activeTab === 'guide' && (
        <main className="flex-1 bg-[#0C0E12]">
          <GuideView config={config} onDownloadZip={handleDownloadZip} />
        </main>
      )}
    </div>
  );
}
