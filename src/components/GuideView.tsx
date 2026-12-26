import type { ToolchainConfig } from '../lib/templates';
import { ArrowRight, Check } from 'lucide-react';

interface GuideViewProps {
  config: ToolchainConfig;
  onDownloadZip: () => void;
}

export function GuideView({ config, onDownloadZip }: GuideViewProps) {
  const target = config.projectName.trim().replace(/[^a-zA-Z0-9_-]/g, '') || 'SwitchLauncher';
  const titleId =
    config.titleId.trim().replace(/^0x/i, '').replace(/[^a-fA-F0-9]/g, '').toUpperCase() ||
    '0100000000001000';
  const branch = config.branch.trim() || 'main';

  const stages = [
    { step: '01', label: 'Push no GitHub', detail: `Branch ${branch}` },
    { step: '02', label: 'devkitpro/devkita64', detail: 'dkp-pacman + SDL2' },
    { step: '03', label: 'Compilação C++17', detail: `${target}.nro + exefs.nsp` },
    { step: '04', label: 'Artifacts & Releases', detail: 'Pronto para download' },
  ];

  const deps = [
    'switch-sdl2',
    'switch-sdl2_image',
    'switch-sdl2_ttf',
    'switch-sdl2_mixer',
    'switch-curl',
    'switch-jansson',
    'switch-libjpeg-turbo',
    'switch-libpng',
    'switch-freetype',
    'switch-dev / switch-tools',
  ];

  return (
    <div className="mx-auto w-full max-w-4xl px-6 py-10 md:px-10">
      <div className="border-b border-[#202632] pb-6">
        <h1 className="text-2xl font-semibold tracking-tight text-[#F1F5F9]">
          Fluxo automático e como baixar os arquivos
        </h1>
        <p className="mt-1.5 text-sm text-[#8F9AB0]">
          Não é necessário ter PC com devkitPro instalado. Cada envio para a branch {branch} gera os dois binários na nuvem.
        </p>
      </div>

      <div className="mt-8 grid grid-cols-1 gap-px overflow-hidden rounded-lg border border-[#202632] bg-[#202632] sm:grid-cols-2 lg:grid-cols-4">
        {stages.map((s) => (
          <div key={s.step} className="bg-[#12161D] px-5 py-4">
            <div className="font-mono text-xs text-[#E63946] tabular-nums">{s.step}</div>
            <div className="mt-1.5 text-sm font-semibold text-[#F1F5F9]">{s.label}</div>
            <div className="mt-0.5 text-xs text-[#8F9AB0]">{s.detail}</div>
          </div>
        ))}
      </div>

      <div className="mt-10 grid grid-cols-1 gap-10 md:grid-cols-2">
        <section>
          <h2 className="text-base font-semibold text-[#F1F5F9]">
            1. Enviar arquivos para o GitHub
          </h2>
          <ol className="mt-4 space-y-3 text-sm leading-relaxed text-[#B3BDD0]">
            <li>
              <button
                type="button"
                onClick={onDownloadZip}
                className="font-medium text-[#E63946] underline decoration-[#E63946]/40 underline-offset-4 hover:decoration-[#E63946]"
              >
                Baixe o repositório .zip
              </button>{' '}
              pelo botão no topo ou copie cada arquivo manualmente nos caminhos exatos indicados na aba Arquivos.
            </li>
            <li>
              Extraia mantendo a pasta oculta <code className="font-mono text-xs text-[#E6E9EF]">.github/workflows/build.yml</code>.
            </li>
            <li>
              Envie para a branch <code className="font-mono text-xs text-[#E6E9EF]">{branch}</code> (o GitHub inicia o workflow automaticamente).
            </li>
          </ol>

          <pre className="mt-5 overflow-x-auto rounded-md border border-[#202632] bg-[#0F131A] p-4 font-mono text-xs leading-relaxed text-[#CBD5E1]">
{`git init
git add .
git commit -m "Setup CI/CD ${target}"
git branch -M ${branch}
git remote add origin https://github.com/SEU_USUARIO/${target}.git
git push -u origin ${branch}`}
          </pre>
        </section>

        <section>
          <h2 className="text-base font-semibold text-[#F1F5F9]">
            2. Baixar os compilados
          </h2>
          <div className="mt-4 space-y-5 text-sm leading-relaxed text-[#B3BDD0]">
            <div>
              <div className="font-medium text-[#E6E9EF]">Pela aba Actions / Artifacts</div>
              <p className="mt-1 text-xs leading-relaxed text-[#8F9AB0]">
                Abra seu repositório no GitHub, clique em <strong className="text-[#CBD5E1]">Actions</strong>, selecione a execução concluída e role até <strong className="text-[#CBD5E1]">Artifacts</strong> no fim da página. Lá estarão os downloads <code className="font-mono text-[#E6E9EF]">{target}-nro</code> e <code className="font-mono text-[#E6E9EF]">{target}-qlaunch-{titleId}</code>.
              </p>
            </div>
            <div>
              <div className="font-medium text-[#E6E9EF]">Pela aba Releases</div>
              <p className="mt-1 text-xs leading-relaxed text-[#8F9AB0]">
                No menu lateral direito do repositório, clique em <strong className="text-[#CBD5E1]">Releases</strong>. Baixe diretamente <code className="font-mono text-[#E6E9EF]">{target}.nro</code> e <code className="font-mono text-[#E6E9EF]">{target}-qlaunch-{titleId}.zip</code> sem precisar descompactar artefatos extras.
              </p>
            </div>
          </div>
        </section>
      </div>

      <section className="mt-10 border-t border-[#202632] pt-8">
        <h2 className="text-base font-semibold text-[#F1F5F9]">
          Estrutura no cartão SD do Switch
        </h2>
        <div className="mt-4 overflow-x-auto rounded-md border border-[#202632] bg-[#0F131A] p-4 font-mono text-xs leading-[1.8] text-[#CBD5E1]">
          <div>sd:/</div>
          <div className="pl-4">
            ├── switch/{target}/<span className="text-[#98C379]">{target}.nro</span>
            <span className="text-[#6B7689]">   ← Teste pelo hbmenu (seguro)</span>
          </div>
          <div className="pl-4">
            └── atmosphere/contents/{titleId}/<span className="text-[#7CC4FA]">exefs.nsp</span>
            <span className="text-[#6B7689]">   ← Substituto do Menu HOME (qlaunch)</span>
          </div>
        </div>
        <p className="mt-3 text-xs leading-relaxed text-[#8F9AB0]">
          Sempre teste primeiro o <code className="font-mono text-[#CBD5E1]">{target}.nro</code> pelo hbmenu. Para reverter o modo <code className="font-mono text-[#CBD5E1]">qlaunch</code> caso ocorra erro no boot do Atmosphère, basta apagar a pasta <code className="font-mono text-[#CBD5E1]">atmosphere/contents/{titleId}/</code> do cartão SD.
        </p>
      </section>

      <section className="mt-10 border-t border-[#202632] pt-8">
        <h2 className="text-base font-semibold text-[#F1F5F9]">
          Dependências verificadas no container devkitA64
        </h2>
        <div className="mt-4 grid grid-cols-2 gap-x-6 gap-y-2.5 sm:grid-cols-3">
          {deps.map((dep) => (
            <div key={dep} className="flex items-center gap-2 font-mono text-xs text-[#CBD5E1]">
              <Check className="h-3.5 w-3.5 shrink-0 text-[#16A34A]" />
              <span>{dep}</span>
            </div>
          ))}
        </div>
        <div className="mt-6 flex items-center gap-2 text-xs text-[#8F9AB0]">
          <ArrowRight className="h-3.5 w-3.5 text-[#E63946]" />
          <span>
            O workflow executa <code className="font-mono text-[#CBD5E1]">dkp-pacman</code> (gerenciador nativo da imagem oficial Docker <code className="font-mono text-[#CBD5E1]">devkitpro/devkita64:latest</code>).
          </span>
        </div>
      </section>
    </div>
  );
}
