import type { ToolchainConfig } from '../lib/templates';
import { RotateCcw } from 'lucide-react';

interface ConfigViewProps {
  config: ToolchainConfig;
  onChange: (next: ToolchainConfig) => void;
  onReset: () => void;
}

export function ConfigView({ config, onChange, onReset }: ConfigViewProps) {
  const update = <K extends keyof ToolchainConfig>(key: K, value: ToolchainConfig[K]) => {
    onChange({ ...config, [key]: value });
  };

  return (
    <div className="mx-auto w-full max-w-4xl px-6 py-10 md:px-10">
      <div className="flex flex-wrap items-end justify-between gap-4 border-b border-[#202632] pb-6">
        <div>
          <h1 className="text-2xl font-semibold tracking-tight text-[#F1F5F9]">
            Parâmetros de compilação
          </h1>
          <p className="mt-1.5 text-sm text-[#8F9AB0]">
            Qualquer alteração abaixo atualiza instantaneamente o workflow, o Makefile, o qlaunch.json e o pacote .zip.
          </p>
        </div>
        <button
          type="button"
          onClick={onReset}
          className="inline-flex items-center gap-2 whitespace-nowrap shrink-0 rounded-md border border-[#283040] bg-[#141922] px-4 py-2 text-xs font-medium text-[#CBD5E1] transition-colors hover:border-[#3A4559] hover:text-white focus-visible:outline-2 focus-visible:outline-offset-2 focus-visible:outline-[#E63946]"
        >
          <RotateCcw className="h-3.5 w-3.5" />
          Restaurar padrão
        </button>
      </div>

      <div className="mt-8 grid grid-cols-1 gap-x-8 gap-y-6 md:grid-cols-2">
        <label className="block">
          <span className="block text-xs font-medium text-[#CBD5E1]">Nome do projeto</span>
          <input
            type="text"
            value={config.projectName}
            onChange={(e) => update('projectName', e.target.value)}
            placeholder="SwitchLauncher"
            className="mt-2 w-full rounded-md border border-[#252D3B] bg-[#12161D] px-3.5 py-2.5 font-mono text-sm text-[#F1F5F9] transition-colors focus:border-[#E63946] focus:outline-none"
          />
          <span className="mt-1.5 block text-xs text-[#6B7689]">
            Define o nome do .nro e o campo name do NPDM (limite de 15 caracteres).
          </span>
        </label>

        <label className="block">
          <span className="block text-xs font-medium text-[#CBD5E1]">Autor (NACP)</span>
          <input
            type="text"
            value={config.author}
            onChange={(e) => update('author', e.target.value)}
            placeholder="SwitchLauncher Team"
            className="mt-2 w-full rounded-md border border-[#252D3B] bg-[#12161D] px-3.5 py-2.5 text-sm text-[#F1F5F9] transition-colors focus:border-[#E63946] focus:outline-none"
          />
        </label>

        <label className="block">
          <span className="block text-xs font-medium text-[#CBD5E1]">Versão (NACP)</span>
          <input
            type="text"
            value={config.version}
            onChange={(e) => update('version', e.target.value)}
            placeholder="0.1.0"
            className="mt-2 w-full rounded-md border border-[#252D3B] bg-[#12161D] px-3.5 py-2.5 font-mono text-sm text-[#F1F5F9] tabular-nums transition-colors focus:border-[#E63946] focus:outline-none"
          />
        </label>

        <label className="block">
          <span className="block text-xs font-medium text-[#CBD5E1]">Branch principal</span>
          <input
            type="text"
            value={config.branch}
            onChange={(e) => update('branch', e.target.value)}
            placeholder="main"
            className="mt-2 w-full rounded-md border border-[#252D3B] bg-[#12161D] px-3.5 py-2.5 font-mono text-sm text-[#F1F5F9] transition-colors focus:border-[#E63946] focus:outline-none"
          />
        </label>

        <label className="block">
          <span className="block text-xs font-medium text-[#CBD5E1]">Title ID (qlaunch)</span>
          <input
            type="text"
            value={config.titleId}
            onChange={(e) => update('titleId', e.target.value)}
            placeholder="0100000000001000"
            className="mt-2 w-full rounded-md border border-[#252D3B] bg-[#12161D] px-3.5 py-2.5 font-mono text-sm text-[#F1F5F9] tabular-nums transition-colors focus:border-[#E63946] focus:outline-none"
          />
          <span className="mt-1.5 block text-xs text-[#6B7689]">
            0100000000001000 é o identificador oficial do Menu HOME no Horizon OS.
          </span>
        </label>

        <div className="grid grid-cols-2 gap-4">
          <label className="block">
            <span className="block text-xs font-medium text-[#CBD5E1]">Stack principal</span>
            <input
              type="text"
              value={config.stackSize}
              onChange={(e) => update('stackSize', e.target.value)}
              placeholder="0x00100000"
              className="mt-2 w-full rounded-md border border-[#252D3B] bg-[#12161D] px-3.5 py-2.5 font-mono text-sm text-[#F1F5F9] tabular-nums transition-colors focus:border-[#E63946] focus:outline-none"
            />
          </label>

          <label className="block">
            <span className="block text-xs font-medium text-[#CBD5E1]">Pool partition</span>
            <select
              value={config.poolPartition}
              onChange={(e) =>
                update('poolPartition', e.target.value as ToolchainConfig['poolPartition'])
              }
              className="mt-2 w-full rounded-md border border-[#252D3B] bg-[#12161D] px-3 py-2.5 text-sm text-[#F1F5F9] transition-colors focus:border-[#E63946] focus:outline-none"
            >
              <option value="1">1 — Applet (recomendado)</option>
              <option value="0">0 — Application</option>
              <option value="2">2 — System</option>
            </select>
          </label>
        </div>
      </div>

      <div className="mt-10 border-t border-[#202632] pt-8">
        <h2 className="text-sm font-semibold text-[#F1F5F9]">Opções do repositório</h2>
        <div className="mt-4 divide-y divide-[#1D222D] border-t border-b border-[#1D222D]">
          <ToggleRow
            title="Publicar GitHub Releases automaticamente"
            description="Cria uma Release com SwitchLauncher.nro e o pacote ZIP de atmosphere/contents a cada push na branch principal ou tag v*."
            checked={config.enableReleases}
            onToggle={() => update('enableReleases', !config.enableReleases)}
          />
          <ToggleRow
            title="Incluir Máquina de Estados nativa (source/)"
            description="Adiciona intro.cpp, profile_select.cpp e home.cpp usando fonte compartilhada (plGetSharedFontByType) e avatares reais (account.h)."
            checked={config.includeStateMachine}
            onToggle={() => update('includeStateMachine', !config.includeStateMachine)}
          />
          <ToggleRow
            title="Usar aarch64-none-elf-pkg-config no Makefile"
            description="Resolve automaticamente dependências transitivas (opusfile, mpg123, harfbuzz, mbedtls, webp) com fallback seguro para linkagem estática."
            checked={config.usePkgConfig}
            onToggle={() => update('usePkgConfig', !config.usePkgConfig)}
          />
        </div>
      </div>
    </div>
  );
}

function ToggleRow({
  title,
  description,
  checked,
  onToggle,
}: {
  title: string;
  description: string;
  checked: boolean;
  onToggle: () => void;
}) {
  return (
    <div className="flex items-start justify-between gap-6 py-4">
      <div>
        <div className="text-sm font-medium text-[#E6E9EF]">{title}</div>
        <p className="mt-1 max-w-2xl text-xs leading-relaxed text-[#8F9AB0]">{description}</p>
      </div>
      <button
        type="button"
        role="switch"
        aria-checked={checked}
        onClick={onToggle}
        className={`relative mt-0.5 inline-flex h-6 w-11 shrink-0 cursor-pointer items-center rounded-full border transition-colors focus-visible:outline-2 focus-visible:outline-offset-2 focus-visible:outline-[#E63946] ${
          checked
            ? 'border-[#E63946] bg-[#E63946]'
            : 'border-[#333C4E] bg-[#1A202B]'
        }`}
      >
        <span
          className={`inline-block h-4 w-4 transform rounded-full bg-white transition-transform ${
            checked ? 'translate-x-5.5' : 'translate-x-1'
          }`}
        />
      </button>
    </div>
  );
}
