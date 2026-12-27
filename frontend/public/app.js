const RARITIES = { common: "Commune", rare: "Rare", epic: "Épique", legendary: "Légendaire" };
const VALID_PLAYER = /^[a-zA-Z0-9_-]{2,32}$/;

const $ = (id) => document.getElementById(id);
const playerInput = $("player");
const searchForm = $("search-form");

let view = "search";
let results = [];
let collection = [];
let query = "";

async function api(path, options) {
  const response = await fetch(`/api${path}`, options);
  if (response.status === 204) return null;
  const body = await response.json().catch(() => null);
  if (!response.ok) throw new Error(body?.error ?? "Le serveur est indisponible");
  return body;
}

const cardsPath = () => `/users/${playerInput.value}/cards`;

function setMessage(text) {
  $("message").textContent = text;
}

// Affiche l'erreur au lieu de laisser l'action échouer en silence.
async function attempt(action) {
  try {
    await action();
  } catch (error) {
    setMessage(error.message);
  }
}

function buildCard(card) {
  const item = $("card-template").content.firstElementChild.cloneNode(true);
  item.dataset.rarity = card.rarity;
  item.querySelector(".rarity").textContent = RARITIES[card.rarity];
  item.querySelector(".extract").textContent = card.extract;

  const link = item.querySelector("a");
  link.textContent = card.title;
  link.href = card.pageUrl;

  const image = item.querySelector("img");
  image.hidden = !card.imageUrl;
  if (card.imageUrl) image.src = card.imageUrl;
  image.addEventListener("error", () => (image.hidden = true));

  const button = item.querySelector("button");
  if (view === "collection") {
    button.textContent = "Retirer";
    button.addEventListener("click", () => removeCard(card, button));
  } else if (collection.some((owned) => owned.pageId === card.pageId)) {
    button.textContent = "Dans la collection";
    button.disabled = true;
  } else {
    button.textContent = "Collectionner";
    button.addEventListener("click", () => collectCard(card, button));
  }
  return item;
}

function render() {
  const cards = view === "search" ? results : collection;
  $("cards").replaceChildren(...cards.map(buildCard));
  searchForm.hidden = view !== "search";
  $("show-search").setAttribute("aria-pressed", String(view === "search"));
  $("show-collection").setAttribute("aria-pressed", String(view === "collection"));

  if (view === "collection") {
    setMessage(
      cards.length
        ? `${cards.length} carte${cards.length > 1 ? "s" : ""} dans la collection`
        : "Votre collection est vide. Cherchez un article pour gagner une première carte.",
    );
  } else if (query) {
    setMessage(cards.length ? "" : `Aucun article trouvé pour « ${query} ».`);
  } else {
    setMessage("Cherchez un article de Wikipédia pour en faire une carte.");
  }
}

async function loadCollection() {
  collection = await api(cardsPath());
  render();
}

async function collectCard(card, button) {
  button.disabled = true;
  await attempt(async () => {
    await api(cardsPath(), {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ pageId: card.pageId }),
    });
    await loadCollection();
    setMessage(`« ${card.title} » rejoint votre collection.`);
  });
  button.disabled = false;
}

async function removeCard(card, button) {
  button.disabled = true;
  await attempt(async () => {
    await api(`${cardsPath()}/${card.pageId}`, { method: "DELETE" });
    await loadCollection();
  });
  button.disabled = false;
}

searchForm.addEventListener("submit", (event) => {
  event.preventDefault();
  attempt(async () => {
    setMessage("Recherche en cours…");
    const text = $("query").value.trim();
    results = await api(`/cards/search?q=${encodeURIComponent(text)}`);
    query = text;
    render();
  });
});

$("show-search").addEventListener("click", () => {
  view = "search";
  render();
});

$("show-collection").addEventListener("click", () => {
  view = "collection";
  attempt(loadCollection);
});

playerInput.addEventListener("change", () => {
  if (!VALID_PLAYER.test(playerInput.value)) {
    playerInput.value = localStorage.getItem("player");
    setMessage("Pseudo : 2 à 32 lettres sans accent, chiffres, tirets.");
    return;
  }
  localStorage.setItem("player", playerInput.value);
  attempt(loadCollection);
});

if (!VALID_PLAYER.test(localStorage.getItem("player") ?? "")) {
  localStorage.setItem("player", `joueur-${Math.floor(Math.random() * 10000)}`);
}
playerInput.value = localStorage.getItem("player");
render();
attempt(loadCollection);
